// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/adblock/adblock_tab_helper.h"

#include <string>
#include <string_view>
#include <utility>

#include "base/containers/flat_set.h"
#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/string_escape.h"
#include "base/memory/read_only_shared_memory_region.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/chrome_isolated_world_ids.h"
#include "content/public/browser/document_user_data.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_handle_user_data.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "elvind/adblock/adblock_prefs.h"
#include "elvind/adblock/adblock_service.h"
#include "elvind/adblock/mojom/adblock_agent.mojom.h"
#include "mojo/public/cpp/bindings/associated_remote.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_provider.h"
#include "url/gurl.h"

namespace elvind::adblock {

namespace {

// Boxes in the HTML of a page are hidden before they are drawn (ADR 20).
// Turn it off with --disable-features=ElvindHideBoxesBeforePaint
BASE_FEATURE(kElvindHideBoxesBeforePaint, base::FEATURE_ENABLED_BY_DEFAULT);

// Adds a style sheet to the page. Runs in an isolated world, so the page's
// own scripts cannot see the function, only the <style> element.
constexpr char kInjectCssScript[] = R"JS(
(function(css) {
  function add() {
    const root = document.head || document.documentElement;
    if (!root) {
      new MutationObserver((records, observer) => {
        if (document.documentElement) {
          observer.disconnect();
          add();
        }
      }).observe(document, {childList: true});
      return;
    }
    const style = document.createElement('style');
    style.textContent = css;
    root.appendChild(style);
  }
  add();
})($1);
)JS";

// Returns the classes and ids used in the page, for the generic rules.
constexpr char kCollectClassesAndIdsScript[] = R"JS(
(function() {
  const classes = new Set();
  const ids = new Set();
  for (const element of document.querySelectorAll('[class],[id]')) {
    if (element.id) ids.add(element.id);
    for (const name of element.classList) classes.add(name);
  }
  return [Array.from(classes), Array.from(ids)];
})();
)JS";

std::vector<std::string> ToStrings(const base::Value* list) {
  std::vector<std::string> out;
  if (!list || !list->is_list()) {
    return out;
  }
  for (const base::Value& item : list->GetList()) {
    if (item.is_string()) {
      out.push_back(item.GetString());
    }
  }
  return out;
}

// The rules of a page are looked up once, before the commit. What is needed of
// them later stays with the document: it goes away with it, and a reload looks
// the rules up again.
class NavigationRules
    : public content::NavigationHandleUserData<NavigationRules> {
 public:
  ~NavigationRules() override = default;

  const ffi::CosmeticResources resources;

 private:
  friend class content::NavigationHandleUserData<NavigationRules>;
  NavigationRules(content::NavigationHandle& navigation_handle,
                  ffi::CosmeticResources resources)
      : resources(std::move(resources)) {}
  NAVIGATION_HANDLE_USER_DATA_KEY_DECL();
};
NAVIGATION_HANDLE_USER_DATA_KEY_IMPL(NavigationRules);

// For the generic rules, which need the classes and ids of the loaded page.
class DocumentRules : public content::DocumentUserData<DocumentRules> {
 public:
  ~DocumentRules() override = default;

  const bool generichide;
  std::vector<std::string> exceptions;
  // The selectors that the looks at the page have added.
  base::flat_set<std::string> hidden;

 private:
  friend class content::DocumentUserData<DocumentRules>;
  DocumentRules(content::RenderFrameHost* frame,
                const ffi::CosmeticResources& resources)
      : content::DocumentUserData<DocumentRules>(frame),
        generichide(resources.generichide) {
    if (generichide) {
      return;
    }
    exceptions.reserve(resources.exceptions.size());
    for (const rust::String& exception : resources.exceptions) {
      exceptions.emplace_back(exception.data(), exception.size());
    }
  }
  DOCUMENT_USER_DATA_KEY_DECL();
};
DOCUMENT_USER_DATA_KEY_IMPL(DocumentRules);

// Items blocked on a page that Chromium prerendered (a site or the address
// bar asked for it), until it is shown.
class PreparedPageCount : public content::DocumentUserData<PreparedPageCount> {
 public:
  ~PreparedPageCount() override = default;

  int count = 0;

 private:
  friend class content::DocumentUserData<PreparedPageCount>;
  explicit PreparedPageCount(content::RenderFrameHost* frame)
      : content::DocumentUserData<PreparedPageCount>(frame) {}
  DOCUMENT_USER_DATA_KEY_DECL();
};
DOCUMENT_USER_DATA_KEY_IMPL(PreparedPageCount);

}  // namespace

AdblockTabHelper::AdblockTabHelper(content::WebContents* web_contents)
    : content::WebContentsObserver(web_contents),
      content::WebContentsUserData<AdblockTabHelper>(*web_contents) {
  // Starts loading the engine, if no tab did yet.
  AdblockService::Get();
}

AdblockTabHelper::~AdblockTabHelper() = default;

bool AdblockTabHelper::IsBlockingEnabled() const {
  Profile* profile =
      Profile::FromBrowserContext(web_contents()->GetBrowserContext());
  return IsBlockingEnabledFor(profile->GetPrefs(),
                              web_contents()->GetLastCommittedURL());
}

void AdblockTabHelper::SetBlockingEnabledForSite(bool enabled) {
  Profile* profile =
      Profile::FromBrowserContext(web_contents()->GetBrowserContext());
  adblock::SetBlockingEnabledForSite(
      profile->GetPrefs(), web_contents()->GetLastCommittedURL(), enabled);
  web_contents()->GetController().Reload(content::ReloadType::NORMAL,
                                         /*check_for_repost=*/true);
  NotifyObservers();
}

void AdblockTabHelper::OnRequestBlocked(content::RenderFrameHost* frame) {
  if (frame->IsInLifecycleState(
          content::RenderFrameHost::LifecycleState::kPrerendering)) {
    // Not of the page in the tab.
    ++PreparedPageCount::GetOrCreateForCurrentDocument(
          frame->GetOutermostMainFrame())
          ->count;
    return;
  }
  ++blocked_count_;
  NotifyObservers();
}

void AdblockTabHelper::AddObserver(Observer* observer) {
  observers_.AddObserver(observer);
}

void AdblockTabHelper::RemoveObserver(Observer* observer) {
  observers_.RemoveObserver(observer);
}

void AdblockTabHelper::NotifyObservers() {
  for (Observer& observer : observers_) {
    observer.OnAdblockStateChanged();
  }
}

void AdblockTabHelper::DidStartNavigation(
    content::NavigationHandle* navigation_handle) {
  if (navigation_handle->IsInPrimaryMainFrame() &&
      !navigation_handle->IsSameDocument()) {
    blocked_count_ = 0;
    NotifyObservers();
  }
}

void AdblockTabHelper::ReadyToCommitNavigation(
    content::NavigationHandle* navigation_handle) {
  // A prerendered page got its rules when it was prepared.
  if (navigation_handle->IsSameDocument() || navigation_handle->IsErrorPage() ||
      navigation_handle->IsPrerenderedPageActivation()) {
    return;
  }
  const GURL& url = navigation_handle->GetURL();
  content::RenderFrameHost* parent =
      navigation_handle->GetParentFrameOrOuterDocument();
  const GURL page_url =
      parent ? parent->GetOutermostMainFrame()->GetLastCommittedURL() : url;
  Profile* profile =
      Profile::FromBrowserContext(web_contents()->GetBrowserContext());
  if (!url.SchemeIsHTTPOrHTTPS() || !page_url.SchemeIsHTTPOrHTTPS() ||
      !IsBlockingEnabledFor(profile->GetPrefs(), page_url)) {
    return;
  }
  std::optional<ffi::CosmeticResources> resources =
      AdblockService::Get()->GetCosmeticResources(url);
  if (!resources) {
    return;
  }
  NavigationRules::CreateForNavigationHandle(*navigation_handle,
                                             *std::move(resources));
  const ffi::CosmeticResources& rules =
      NavigationRules::GetForNavigationHandle(*navigation_handle)->resources;
  const rust::String& script = rules.injected_script;
  base::ReadOnlySharedMemoryRegion names;
  if (!rules.generichide &&
      base::FeatureList::IsEnabled(kElvindHideBoxesBeforePaint)) {
    names = AdblockService::Get()->GetHiddenNames();
  }
  if (script.empty() && !names.IsValid()) {
    return;
  }
  // Sent on the frame's channel, ahead of the commit of the navigation.
  mojo::AssociatedRemote<mojom::AdblockAgent> agent;
  navigation_handle->GetRenderFrameHost()
      ->GetRemoteAssociatedInterfaces()
      ->GetInterface(&agent);
  if (names.IsValid()) {
    std::vector<std::string> exceptions;
    for (const rust::String& exception : rules.exceptions) {
      exceptions.emplace_back(exception.data(), exception.size());
    }
    agent->SetHiddenNames(url, std::move(names), exceptions);
  }
  if (!script.empty()) {
    agent->SetScriptlets(url, std::string(script.data(), script.size()));
  }
}

bool AdblockTabHelper::ShouldFilter(content::RenderFrameHost* frame) const {
  if (!frame || !frame->IsRenderFrameLive()) {
    return false;
  }
  Profile* profile =
      Profile::FromBrowserContext(web_contents()->GetBrowserContext());
  const GURL& page_url = frame->GetOutermostMainFrame()->GetLastCommittedURL();
  return page_url.SchemeIsHTTPOrHTTPS() &&
         frame->GetLastCommittedURL().SchemeIsHTTPOrHTTPS() &&
         IsBlockingEnabledFor(profile->GetPrefs(), page_url);
}

void AdblockTabHelper::DidFinishNavigation(
    content::NavigationHandle* navigation_handle) {
  if (!navigation_handle->HasCommitted() ||
      navigation_handle->IsSameDocument() || navigation_handle->IsErrorPage()) {
    return;
  }
  if (navigation_handle->IsPrerenderedPageActivation()) {
    if (const PreparedPageCount* const prepared =
            PreparedPageCount::GetForCurrentDocument(
                navigation_handle->GetRenderFrameHost())) {
      blocked_count_ += prepared->count;
    }
    NotifyObservers();
    return;
  }
  if (navigation_handle->IsInPrimaryMainFrame()) {
    NotifyObservers();
  }
  content::RenderFrameHost* const frame =
      navigation_handle->GetRenderFrameHost();
  if (!ShouldFilter(frame)) {
    return;
  }
  if (const NavigationRules* const rules =
          NavigationRules::GetForNavigationHandle(*navigation_handle)) {
    InjectHideSelectors(frame, rules->resources);
  } else if (!DocumentRules::GetForCurrentDocument(frame)) {
    // The lists were still loading before the commit.
    if (std::optional<ffi::CosmeticResources> resources =
            AdblockService::Get()->GetCosmeticResources(
                frame->GetLastCommittedURL())) {
      InjectHideSelectors(frame, *resources);
    }
  }
}

void AdblockTabHelper::DOMContentLoaded(
    content::RenderFrameHost* render_frame_host) {
  CollectClassesAndIds(render_frame_host);
}

void AdblockTabHelper::DidFinishLoad(content::RenderFrameHost* render_frame_host,
                                     const GURL& validated_url) {
  CollectClassesAndIds(render_frame_host);
}

void AdblockTabHelper::InjectHideSelectors(
    content::RenderFrameHost* frame,
    const ffi::CosmeticResources& resources) {
  DocumentRules::CreateForCurrentDocument(frame, resources);
  if (!resources.style_rules.empty()) {
    std::string css;
    for (const rust::String& rule : resources.style_rules) {
      css.append(rule.data(), rule.size());
      css += '\n';
    }
    InjectStyleSheet(frame, css);
  }
  if (resources.hide_selectors.empty()) {
    return;
  }
  std::vector<std::string> selectors;
  selectors.reserve(resources.hide_selectors.size());
  for (const rust::String& selector : resources.hide_selectors) {
    selectors.emplace_back(selector.data(), selector.size());
  }
  InjectCss(frame, selectors);
}

void AdblockTabHelper::CollectClassesAndIds(content::RenderFrameHost* frame) {
  if (!ShouldFilter(frame)) {
    return;
  }
  frame->ExecuteJavaScriptInIsolatedWorld(
      base::UTF8ToUTF16(std::string_view(kCollectClassesAndIdsScript)),
      base::BindOnce(&AdblockTabHelper::OnClassesAndIds,
                     weak_factory_.GetWeakPtr(), frame->GetGlobalId()),
      ISOLATED_WORLD_ID_CHROME_INTERNAL);
}

void AdblockTabHelper::OnClassesAndIds(
    content::GlobalRenderFrameHostId frame_id,
    base::Value result) {
  content::RenderFrameHost* frame = content::RenderFrameHost::FromID(frame_id);
  if (!ShouldFilter(frame) || !result.is_list() ||
      result.GetList().size() != 2) {
    return;
  }
  DocumentRules* rules = DocumentRules::GetForCurrentDocument(frame);
  if (!rules) {
    // The lists were still loading at the commit.
    const std::optional<ffi::CosmeticResources> resources =
        AdblockService::Get()->GetCosmeticResources(
            frame->GetLastCommittedURL());
    if (!resources) {
      return;
    }
    DocumentRules::CreateForCurrentDocument(frame, *resources);
    rules = DocumentRules::GetForCurrentDocument(frame);
  }
  if (rules->generichide) {
    return;
  }
  std::vector<std::string> selectors =
      AdblockService::Get()->GetHiddenClassIdSelectors(
          ToStrings(&result.GetList()[0]), ToStrings(&result.GetList()[1]),
          rules->exceptions);
  // Not what an earlier look added: a style sheet makes the page compute its
  // styles again.
  std::erase_if(selectors, [rules](const std::string& selector) {
    return !rules->hidden.insert(selector).second;
  });
  if (!selectors.empty()) {
    InjectCss(frame, selectors);
  }
}

void AdblockTabHelper::InjectCss(content::RenderFrameHost* frame,
                                 const std::vector<std::string>& selectors) {
  // One rule per selector: a selector the browser does not understand then
  // drops only its own rule.
  std::string css;
  for (const std::string& selector : selectors) {
    css += selector;
    css += "{display:none!important}\n";
  }
  InjectStyleSheet(frame, css);
}

void AdblockTabHelper::InjectStyleSheet(content::RenderFrameHost* frame,
                                        const std::string& css) {
  std::string script = kInjectCssScript;
  std::string quoted = base::GetQuotedJSONString(css);
  size_t pos = script.find("$1");
  script.replace(pos, 2, quoted);
  frame->ExecuteJavaScriptInIsolatedWorld(base::UTF8ToUTF16(script),
                                          base::DoNothing(),
                                          ISOLATED_WORLD_ID_CHROME_INTERNAL);
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(AdblockTabHelper);

}  // namespace elvind::adblock

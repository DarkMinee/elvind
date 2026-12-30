// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/adblock/adblock_tab_helper.h"

#include <set>
#include <string>
#include <string_view>
#include <utility>

#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/string_escape.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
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

// The generic rules need the classes and ids of the page. Without this they
// are read only once the whole page has arrived, and the empty box of a
// blocked ad stays in sight until then. Try it with
// --enable-features=ElvindEarlyGenericHiding
BASE_FEATURE(kElvindEarlyGenericHiding, base::FEATURE_DISABLED_BY_DEFAULT);

// Every early look takes time from the page while it loads, so there are few:
// 40, 120, 280, 600 and 1240 ms after the navigation, as each pause is twice
// the one before. The first ones come before most pages draw anything; the
// look at the complete page does the rest.
constexpr base::TimeDelta kFirstEarlyLookupPause = base::Milliseconds(40);
constexpr int kMaxEarlyLookups = 5;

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

// The same for the elements added since the last call, at most 3000 at a time.
// A page arrives from top to bottom, so it goes on from the element it stopped
// at; what a script adds higher up is found by the script above, at the end.
// It splits the class attribute itself, and only when it is new: classList
// would make one more object for every element.
constexpr char kCollectNewClassesAndIdsScript[] = R"JS(
(function() {
  const state = globalThis.elvindEarlyHiding ??=
      {next: 0, attributes: new Set(), classes: new Set(), ids: new Set()};
  const classes = [];
  const ids = [];
  const elements = document.getElementsByTagName('*');
  const end = Math.min(elements.length, state.next + 3000);
  for (; state.next < end; state.next++) {
    const element = elements[state.next];
    const id = element.getAttribute('id');
    if (id && !state.ids.has(id)) {
      state.ids.add(id);
      ids.push(id);
    }
    const attribute = element.getAttribute('class');
    if (!attribute || state.attributes.has(attribute)) {
      continue;
    }
    state.attributes.add(attribute);
    for (const name of attribute.split(/[\t\n\f\r ]+/)) {
      if (name && !state.classes.has(name)) {
        state.classes.add(name);
        classes.push(name);
      }
    }
  }
  return [classes, ids];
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

  // The early looks at the page (LookForClassesEarly): how many, the pause
  // before the next one, and the selectors they have hidden already.
  int early_lookups = 0;
  base::TimeDelta early_pause = kFirstEarlyLookupPause;
  std::set<std::string> early_hidden;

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

// Items blocked on a page prepared before the click (ADR 18), until it is
// shown.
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
  // A page prepared before the click got its rules when it was prepared.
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
  const rust::String& script =
      NavigationRules::GetForNavigationHandle(*navigation_handle)
          ->resources.injected_script;
  if (script.empty()) {
    return;
  }
  // Sent on the frame's channel, ahead of the commit of the navigation.
  mojo::AssociatedRemote<mojom::AdblockAgent> agent;
  navigation_handle->GetRenderFrameHost()
      ->GetRemoteAssociatedInterfaces()
      ->GetInterface(&agent);
  agent->SetScriptlets(url, std::string(script.data(), script.size()));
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
  if (navigation_handle->IsInPrimaryMainFrame() &&
      base::FeatureList::IsEnabled(kElvindEarlyGenericHiding)) {
    ScheduleEarlyLook(frame);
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
  const DocumentRules* rules = DocumentRules::GetForCurrentDocument(frame);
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
  std::erase_if(selectors, [rules](const std::string& selector) {
    return rules->early_hidden.contains(selector);
  });
  if (!selectors.empty()) {
    InjectCss(frame, selectors);
  }
}

void AdblockTabHelper::ScheduleEarlyLook(content::RenderFrameHost* frame) {
  DocumentRules* const rules = DocumentRules::GetForCurrentDocument(frame);
  if (!rules || rules->generichide ||
      rules->early_lookups >= kMaxEarlyLookups) {
    return;
  }
  ++rules->early_lookups;
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(&AdblockTabHelper::LookForClassesEarly,
                     weak_factory_.GetWeakPtr(), frame->GetWeakDocumentPtr()),
      rules->early_pause);
  rules->early_pause *= 2;
}

void AdblockTabHelper::LookForClassesEarly(content::WeakDocumentPtr document) {
  content::RenderFrameHost* const frame = document.AsRenderFrameHostIfValid();
  if (!ShouldFilter(frame) || frame->IsDOMContentLoaded()) {
    return;
  }
  frame->ExecuteJavaScriptInIsolatedWorld(
      base::UTF8ToUTF16(std::string_view(kCollectNewClassesAndIdsScript)),
      base::BindOnce(&AdblockTabHelper::OnEarlyClassesAndIds,
                     weak_factory_.GetWeakPtr(), document),
      ISOLATED_WORLD_ID_CHROME_INTERNAL);
}

void AdblockTabHelper::OnEarlyClassesAndIds(content::WeakDocumentPtr document,
                                            base::Value result) {
  content::RenderFrameHost* const frame = document.AsRenderFrameHostIfValid();
  if (!ShouldFilter(frame) || !result.is_list() ||
      result.GetList().size() != 2) {
    return;
  }
  DocumentRules* const rules = DocumentRules::GetForCurrentDocument(frame);
  if (!rules) {
    return;
  }
  const std::vector<std::string> classes = ToStrings(&result.GetList()[0]);
  const std::vector<std::string> ids = ToStrings(&result.GetList()[1]);
  if (!classes.empty() || !ids.empty()) {
    std::vector<std::string> selectors =
        AdblockService::Get()->GetHiddenClassIdSelectors(classes, ids,
                                                         rules->exceptions);
    // A rule can come back with another of its classes.
    std::erase_if(selectors, [rules](const std::string& selector) {
      return !rules->early_hidden.insert(selector).second;
    });
    if (!selectors.empty()) {
      InjectCss(frame, selectors);
    }
  }
  ScheduleEarlyLook(frame);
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

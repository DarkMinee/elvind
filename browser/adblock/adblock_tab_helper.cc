// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/adblock/adblock_tab_helper.h"

#include <string_view>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/string_escape.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/chrome_isolated_world_ids.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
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

void AdblockTabHelper::OnRequestBlocked() {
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
  if (navigation_handle->IsSameDocument() ||
      navigation_handle->IsErrorPage()) {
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
  if (!resources || resources->injected_script.empty()) {
    return;
  }
  // Sent on the frame's channel, ahead of the commit of the navigation.
  mojo::AssociatedRemote<mojom::AdblockAgent> agent;
  navigation_handle->GetRenderFrameHost()
      ->GetRemoteAssociatedInterfaces()
      ->GetInterface(&agent);
  agent->SetScriptlets(url, std::string(resources->injected_script.data(),
                                        resources->injected_script.size()));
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
  if (navigation_handle->IsInPrimaryMainFrame()) {
    NotifyObservers();
  }
  InjectHideSelectors(navigation_handle->GetRenderFrameHost());
}

void AdblockTabHelper::DOMContentLoaded(
    content::RenderFrameHost* render_frame_host) {
  CollectClassesAndIds(render_frame_host);
}

void AdblockTabHelper::DidFinishLoad(content::RenderFrameHost* render_frame_host,
                                     const GURL& validated_url) {
  CollectClassesAndIds(render_frame_host);
}

void AdblockTabHelper::InjectHideSelectors(content::RenderFrameHost* frame) {
  if (!ShouldFilter(frame)) {
    return;
  }
  std::optional<ffi::CosmeticResources> resources =
      AdblockService::Get()->GetCosmeticResources(frame->GetLastCommittedURL());
  if (!resources || resources->hide_selectors.empty()) {
    return;
  }
  std::vector<std::string> selectors;
  selectors.reserve(resources->hide_selectors.size());
  for (const rust::String& selector : resources->hide_selectors) {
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
  std::optional<ffi::CosmeticResources> resources =
      AdblockService::Get()->GetCosmeticResources(frame->GetLastCommittedURL());
  if (!resources || resources->generichide) {
    return;
  }
  std::vector<std::string> exceptions;
  for (const rust::String& exception : resources->exceptions) {
    exceptions.emplace_back(exception.data(), exception.size());
  }
  std::vector<std::string> selectors =
      AdblockService::Get()->GetHiddenClassIdSelectors(
          ToStrings(&result.GetList()[0]), ToStrings(&result.GetList()[1]),
          exceptions);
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

// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Per tab: counts the blocked requests of the page and hides the page
// elements that the cosmetic filters name (ADR 9).

#ifndef ELVIND_ADBLOCK_ADBLOCK_TAB_HELPER_H_
#define ELVIND_ADBLOCK_ADBLOCK_TAB_HELPER_H_

#include <string>
#include <vector>

#include "base/memory/weak_ptr.h"
#include "base/observer_list.h"
#include "base/observer_list_types.h"
#include "base/values.h"
#include "content/public/browser/global_routing_id.h"
#include "content/public/browser/weak_document_ptr.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"

namespace content {
class RenderFrameHost;
}

namespace elvind::adblock {

namespace ffi {
struct CosmeticResources;
}

class AdblockTabHelper
    : public content::WebContentsObserver,
      public content::WebContentsUserData<AdblockTabHelper> {
 public:
  class Observer : public base::CheckedObserver {
   public:
    // The number of blocked items, or whether blocking applies, changed.
    virtual void OnAdblockStateChanged() = 0;
  };

  AdblockTabHelper(const AdblockTabHelper&) = delete;
  AdblockTabHelper& operator=(const AdblockTabHelper&) = delete;
  ~AdblockTabHelper() override;

  // Items blocked on the page shown in the tab.
  int blocked_count() const { return blocked_count_; }

  // Whether blocking applies to the page shown in the tab.
  bool IsBlockingEnabled() const;

  // Turns blocking on or off for the site of the page and reloads it.
  void SetBlockingEnabledForSite(bool enabled);

  // `frame`: the frame that made the request.
  void OnRequestBlocked(content::RenderFrameHost* frame);

  void AddObserver(Observer* observer);
  void RemoveObserver(Observer* observer);

  // content::WebContentsObserver:
  void DidStartNavigation(
      content::NavigationHandle* navigation_handle) override;
  void ReadyToCommitNavigation(
      content::NavigationHandle* navigation_handle) override;
  void DidFinishNavigation(
      content::NavigationHandle* navigation_handle) override;
  void DOMContentLoaded(content::RenderFrameHost* render_frame_host) override;
  void DidFinishLoad(content::RenderFrameHost* render_frame_host,
                     const GURL& validated_url) override;

 private:
  friend class content::WebContentsUserData<AdblockTabHelper>;

  explicit AdblockTabHelper(content::WebContents* web_contents);

  bool ShouldFilter(content::RenderFrameHost* frame) const;
  void InjectHideSelectors(content::RenderFrameHost* frame,
                           const ffi::CosmeticResources& resources);
  void CollectClassesAndIds(content::RenderFrameHost* frame);
  void OnClassesAndIds(content::GlobalRenderFrameHostId frame_id,
                       base::Value result);
  // While the page is still arriving: a few times, looks up the classes and
  // ids added since the last time and hides what the generic rules name.
  void ScheduleEarlyLook(content::RenderFrameHost* frame);
  void LookForClassesEarly(content::WeakDocumentPtr document);
  void OnEarlyClassesAndIds(content::WeakDocumentPtr document,
                            base::Value result);
  void InjectCss(content::RenderFrameHost* frame,
                 const std::vector<std::string>& selectors);
  void InjectStyleSheet(content::RenderFrameHost* frame,
                        const std::string& css);
  void NotifyObservers();

  int blocked_count_ = 0;
  base::ObserverList<Observer> observers_;
  base::WeakPtrFactory<AdblockTabHelper> weak_factory_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}  // namespace elvind::adblock

#endif  // ELVIND_ADBLOCK_ADBLOCK_TAB_HELPER_H_

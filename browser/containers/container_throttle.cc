// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/containers/container_throttle.h"

#include <memory>
#include <optional>

#include "base/functional/bind.h"
#include "base/task/sequenced_task_runner.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/reload_type.h"
#include "content/public/browser/web_contents.h"
#include "elvind/containers/container_actions.h"
#include "elvind/containers/container_store.h"
#include "elvind/containers/containers.h"
#include "elvind/containers/site_exceptions.h"
#include "elvind/containers/site_rules.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace elvind::containers {

// static
void ContainerThrottle::MaybeCreateAndAdd(
    content::NavigationThrottleRegistry& registry) {
  content::NavigationHandle& handle = registry.GetNavigationHandle();
  if (!handle.IsInPrimaryMainFrame() && !handle.IsInPrerenderedMainFrame()) {
    return;
  }
  const ContainerStore* const store =
      ContainerStore::From(handle.GetWebContents()->GetBrowserContext());
  if (store && store->enabled() && !store->site_rules().empty()) {
    registry.AddThrottle(std::make_unique<ContainerThrottle>(registry));
  }
}

ContainerThrottle::ContainerThrottle(
    content::NavigationThrottleRegistry& registry)
    : content::NavigationThrottle(registry) {}

ContainerThrottle::~ContainerThrottle() = default;

content::NavigationThrottle::ThrottleCheckResult
ContainerThrottle::WillStartRequest() {
  return Check();
}

content::NavigationThrottle::ThrottleCheckResult
ContainerThrottle::WillRedirectRequest() {
  return Check();
}

const char* ContainerThrottle::GetNameForLogging() {
  return "ElvindContainerThrottle";
}

content::NavigationThrottle::ThrottleCheckResult ContainerThrottle::Check() {
  if (GetOtherContainer().empty()) {
    return PROCEED;
  }
  // A page prepared in advance would come in later without this check. The
  // real one, if it is asked for, gets it.
  if (navigation_handle()->IsInPrerenderedMainFrame()) {
    return CANCEL_AND_IGNORE;
  }
  // Later: a new tab may not be in its window yet, and the move can delete
  // this one.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&ContainerThrottle::Move, weak_factory_.GetWeakPtr()));
  return DEFER;
}

std::string ContainerThrottle::GetOtherContainer() {
  content::NavigationHandle* const handle = navigation_handle();
  content::WebContents* const contents = handle->GetWebContents();
  const GURL& url = handle->GetURL();
  // What was opened here before stays here: back and forward, a restored tab,
  // a reload. A form that was sent cannot be sent again elsewhere. A window
  // that talks to the page that opened it, as those to sign in do, must stay
  // with it.
  if (handle->IsHistory() ||
      handle->GetReloadType() != content::ReloadType::NONE ||
      handle->IsPost() || handle->IsFormSubmission() || contents->HasOpener()) {
    return std::string();
  }
  const std::string site = GetSite(url);
  const std::string id = ContainerStore::From(contents->GetBrowserContext())
                             ->GetContainerForSite(site);
  if (id.empty() || id == GetContainerId(contents) ||
      SiteExceptions::Has(contents, url)) {
    return std::string();
  }
  // Within a site that is open here already, the links go on here.
  const std::optional<url::Origin>& initiator = handle->GetInitiatorOrigin();
  if (GetSite(contents->GetLastCommittedURL()) == site ||
      (initiator && GetSite(initiator->GetURL()) == site)) {
    return std::string();
  }
  return id;
}

void ContainerThrottle::Move() {
  content::NavigationHandle* const handle = navigation_handle();
  content::WebContents* const contents = handle->GetWebContents();
  // Again: the list may have changed, or the tab become an exception.
  const std::string id = GetOtherContainer();
  if (id.empty() || !CanMove(contents)) {
    Resume();
    return;
  }
  const GURL url = handle->GetURL();
  // A page that goes elsewhere by itself leaves its tab, as it would have.
  const bool by_user =
      !handle->IsRendererInitiated() || handle->HasUserGesture();
  base::WeakPtr<content::WebContents> weak_contents = contents->GetWeakPtr();
  // Deletes this.
  CancelDeferredNavigation(CANCEL_AND_IGNORE);
  if (weak_contents) {
    MoveToContainer(weak_contents.get(), url, id, /*keep_page=*/by_user);
  }
}

}  // namespace elvind::containers

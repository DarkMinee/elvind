// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Opens a page in the container its site has a rule for (ADR 16), before
// anything is asked of the site.

#ifndef ELVIND_CONTAINERS_CONTAINER_THROTTLE_H_
#define ELVIND_CONTAINERS_CONTAINER_THROTTLE_H_

#include <string>

#include "base/memory/weak_ptr.h"
#include "content/public/browser/navigation_throttle.h"

namespace elvind::containers {

class ContainerThrottle : public content::NavigationThrottle {
 public:
  // Only for a page of a tab, and if there are rules.
  static void MaybeCreateAndAdd(content::NavigationThrottleRegistry& registry);

  explicit ContainerThrottle(content::NavigationThrottleRegistry& registry);
  ContainerThrottle(const ContainerThrottle&) = delete;
  ContainerThrottle& operator=(const ContainerThrottle&) = delete;
  ~ContainerThrottle() override;

  // content::NavigationThrottle:
  ThrottleCheckResult WillStartRequest() override;
  ThrottleCheckResult WillRedirectRequest() override;
  const char* GetNameForLogging() override;

 private:
  ThrottleCheckResult Check();
  // The container the page must open in. Empty if it may stay in this tab.
  std::string GetOtherContainer();
  // The end of a check that found another container: the page opens there, or
  // goes on here if this is not a tab of a normal window.
  void Move();

  base::WeakPtrFactory<ContainerThrottle> weak_factory_{this};
};

}  // namespace elvind::containers

#endif  // ELVIND_CONTAINERS_CONTAINER_THROTTLE_H_

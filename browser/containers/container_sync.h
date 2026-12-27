// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// What the devices of a sync chain tell each other about the containers (ADR
// 16): a dictionary with an entry for each container, for each site with a rule
// and for the switch. Every entry has the time of its last change, and stays,
// empty, when what it is about is deleted. To merge two dictionaries is to take
// the newer of each entry, so in whatever order the devices meet they end up
// with the same. No cookies, no site data: those never leave the device. No
// browser code, so that it can be tested alone.

#ifndef ELVIND_CONTAINERS_CONTAINER_SYNC_H_
#define ELVIND_CONTAINERS_CONTAINER_SYNC_H_

#include <optional>
#include <vector>

#include "base/containers/span.h"
#include "base/time/time.h"
#include "base/values.h"
#include "elvind/containers/container_list.h"
#include "elvind/containers/site_rules.h"

namespace elvind::containers {

// The time of what was there before the first sync: any later change wins.
base::Time GetFirstSyncTime();

// The newer of each entry of the two. What is not an entry is left out.
base::DictValue MergeSyncState(const base::DictValue& a,
                               const base::DictValue& b);

// The containers of `state`, in order. `initial` are the ones there are at the
// first start: they are not in `state` until someone changes or deletes them,
// so on each device they keep the names in its language.
std::vector<Container> GetSyncedContainers(const base::DictValue& state,
                                           base::span<const Container> initial);
SiteRules GetSyncedSiteRules(const base::DictValue& state);
// No value if no device ever used the switch.
std::optional<bool> GetSyncedEnabled(const base::DictValue& state);

// Write in `state` what is different in the values of this device, as changed
// at `now`. True if something was. The containers that another device deleted
// and this one still has (Container::removed_elsewhere) are not a difference.
bool RecordContainers(base::DictValue& state,
                      base::span<const Container> containers,
                      base::span<const Container> initial,
                      base::Time now);
bool RecordSiteRules(base::DictValue& state,
                     const SiteRules& rules,
                     base::Time now);
bool RecordEnabled(base::DictValue& state, bool enabled, base::Time now);

}  // namespace elvind::containers

#endif  // ELVIND_CONTAINERS_CONTAINER_SYNC_H_

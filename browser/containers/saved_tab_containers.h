// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The container of each tab of the saved tab groups (ADR 16), so that a group
// opens again with every tab in its own. In the preferences, by the sync id of
// the tab: only on this device. GroupContainers writes it; the code of the
// saved groups reads it here.
//
// A saved tab whose container is off or gone is "missing": it does not open,
// but it stays in the saved group. This holds also with the feature off.

#ifndef ELVIND_CONTAINERS_SAVED_TAB_CONTAINERS_H_
#define ELVIND_CONTAINERS_SAVED_TAB_CONTAINERS_H_

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "base/uuid.h"
#include "components/saved_tab_groups/public/types.h"

class Profile;

namespace content {
class WebContents;
}

namespace tab_groups {
class SavedTabGroup;
class SavedTabGroupTab;
}  // namespace tab_groups

namespace tabs {
class TabInterface;
}

namespace elvind::containers {

// The container to open the saved tab in, empty for none. No value where there
// are no containers.
std::optional<std::string> GetSavedTabContainer(Profile* profile,
                                                const base::Uuid& saved_tab);
// The same. To be used while a change of another device comes in: the
// preferences may not have it yet.
std::optional<std::string> GetSavedTabContainer(
    Profile* profile,
    const tab_groups::SavedTabGroupTab& saved_tab);

// Empty `id` for no container. True if it was another one.
bool SetSavedTabContainer(Profile* profile,
                          const base::Uuid& saved_tab,
                          const std::string& id);

// False if its container is off or gone.
bool CanOpenSavedTab(Profile* profile, const base::Uuid& saved_tab);
bool CanOpenSavedTab(Profile* profile,
                     const tab_groups::SavedTabGroupTab& saved_tab);

// Whether the tab, of a group that is open, is not open because of its
// container.
bool IsSavedTabMissing(Profile* profile,
                       const tab_groups::SavedTabGroupTab& saved_tab);
size_t CountMissingTabs(Profile* profile,
                        const tab_groups::SavedTabGroup& group);

// The place in the saved group of the tab that is at `index` among the open
// ones. `moved` is that tab, if the saved group has it already.
int GetSavedIndex(Profile* profile,
                  const tab_groups::SavedTabGroup& group,
                  int index,
                  std::optional<tab_groups::LocalTabID> moved);

// Whether no other tab of the group is open: at most, some are missing.
bool IsLastOpenTab(Profile* profile,
                   const tab_groups::SavedTabGroup& group,
                   const tab_groups::LocalTabID& tab);

// Whether the saved group keeps the tab of `contents`, that is closing: the
// switch closes it, not the user.
bool KeepSavedTab(content::WebContents* contents);

// Whether a tab of the saved group, or of the open one, is in a container.
bool HasContainers(Profile* profile,
                   const tab_groups::SavedTabGroup& group,
                   const std::vector<tabs::TabInterface*>& tabs);

// Pairs the open tabs of a restored group with the saved ones, never across
// containers. The tabs that match none are left out.
std::map<tabs::TabInterface*, base::Uuid> MatchSavedTabs(
    Profile* profile,
    const tab_groups::SavedTabGroup& group,
    const std::vector<tabs::TabInterface*>& tabs);

}  // namespace elvind::containers

#endif  // ELVIND_CONTAINERS_SAVED_TAB_CONTAINERS_H_

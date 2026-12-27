// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Which container the new tabs of a tab group open in (ADR 16), chosen in the
// editor of the group, and the container of each tab of a saved group, for when
// it opens again (saved_tab_containers.h). Kept in the preferences by the sync
// id of the group; a group that is not saved keeps it in memory. Both are also
// fields of the saved group and of its tabs, that go to the other devices with
// it (SavedTabGroup::elvind_container()): there the last change of any device.

#ifndef ELVIND_CONTAINERS_GROUP_CONTAINERS_H_
#define ELVIND_CONTAINERS_GROUP_CONTAINERS_H_

#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/supports_user_data.h"
#include "base/uuid.h"
#include "components/saved_tab_groups/public/tab_group_sync_service.h"
#include "components/tab_groups/tab_group_id.h"

class PrefService;
class Profile;

namespace content {
class WebContents;
}

namespace elvind::containers {

class GroupContainers : public base::SupportsUserData::Data,
                        public tab_groups::TabGroupSyncService::Observer {
 public:
  GroupContainers(Profile* profile, tab_groups::TabGroupSyncService* service);
  GroupContainers(const GroupContainers&) = delete;
  GroupContainers& operator=(const GroupContainers&) = delete;
  ~GroupContainers() override;

  // Null where there are no containers.
  static GroupContainers* From(Profile* profile);

  // Empty for no container: also if the one chosen was deleted or the
  // containers are off.
  std::string Get(const tab_groups::TabGroupId& group) const;
  void Set(const tab_groups::TabGroupId& group, const std::string& id);

  // A group made from tabs that are all in one container starts with that one.
  void OnGroupCreated(const tab_groups::TabGroupId& group,
                      const std::vector<content::WebContents*>& tabs);

  // Whether the group is a saved one.
  bool IsSaved(const tab_groups::TabGroupId& group) const;

  // tab_groups::TabGroupSyncService::Observer:
  void OnInitialized() override;
  void OnWillBeDestroyed() override;
  void OnTabGroupAdded(const tab_groups::SavedTabGroup& group,
                       tab_groups::TriggerSource source) override;
  void OnTabGroupUpdated(const tab_groups::SavedTabGroup& group,
                         tab_groups::TriggerSource source) override;
  void OnTabGroupRemoved(const base::Uuid& sync_id,
                         tab_groups::TriggerSource source) override;
  void OnTabGroupLocalIdChanged(
      const base::Uuid& sync_id,
      const std::optional<tab_groups::LocalTabGroupID>& local_id) override;

 private:
  // The group is saved now: its container goes from memory to the preferences.
  void SaveUnsaved(const tab_groups::TabGroupId& group,
                   const base::Uuid& sync_id);

  // Saves the containers of the open tabs of the saved groups, and takes from
  // the other devices those of the closed ones. An open tab stays where it is.
  void RecordTabs(const tab_groups::SavedTabGroup& group);
  void RecordAllTabs();
  void RecordAllTabsLater();
  // Tells the other devices the container of a group, or of a tab of it. Later:
  // the service may be in the middle of a change.
  void PublishLater(const base::Uuid& group,
                    std::optional<base::Uuid> tab,
                    const std::string& id);
  void Publish();
  // Forgets the tabs of `group` that are not in `saved_tabs` any more.
  void ForgetTabs(const base::Uuid& group,
                  const std::set<base::Uuid>& saved_tabs);

  const raw_ptr<Profile> profile_;
  // Null without saved groups.
  raw_ptr<tab_groups::TabGroupSyncService> service_;
  std::map<tab_groups::TabGroupId, std::string> unsaved_;
  // The tabs of every saved group seen, to know which ones go.
  std::map<base::Uuid, std::set<base::Uuid>> known_tabs_;
  bool record_pending_ = false;
  // What Publish() tells: the container by group and tab.
  std::map<std::pair<base::Uuid, std::optional<base::Uuid>>, std::string>
      to_publish_;
  base::CallbackListSubscription tabs_subscription_;
  base::WeakPtrFactory<GroupContainers> weak_factory_{this};
};

}  // namespace elvind::containers

#endif  // ELVIND_CONTAINERS_GROUP_CONTAINERS_H_

// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The icon a group of tabs can have instead of the first letter of its name
// (ADR 12). Kept in a profile pref by the sync id of the saved group, so it
// comes back with the group after a restart, when it is opened again and in
// another window. It is not synced: the sync format has no room for it. A group
// that is not saved (incognito) keeps its icon in memory only.

#ifndef ELVIND_TABS_GROUP_ICONS_H_
#define ELVIND_TABS_GROUP_ICONS_H_

#include <map>
#include <string>
#include <string_view>
#include <utility>

#include "base/callback_list.h"
#include "base/containers/span.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/supports_user_data.h"
#include "components/saved_tab_groups/public/tab_group_sync_service.h"
#include "components/tab_groups/tab_group_id.h"

class PrefService;
class Profile;

namespace gfx {
struct VectorIcon;
}

namespace elvind::tabs {

struct GroupIcon {
  // Kept in the pref: never change one.
  std::string_view id;
  const raw_ref<const gfx::VectorIcon> icon;
  int name_message_id;
};

// In the order they are offered in.
base::span<const GroupIcon> GetGroupIcons();

// The first letter of the name of a group, or the emoji the name starts with.
// `name` has no spaces around it. Empty if the group has no name.
std::u16string_view FirstLetter(std::u16string_view name);

class GroupIconStore : public base::SupportsUserData::Data,
                       public tab_groups::TabGroupSyncService::Observer {
 public:
  GroupIconStore(PrefService* prefs, tab_groups::TabGroupSyncService* service);
  GroupIconStore(const GroupIconStore&) = delete;
  GroupIconStore& operator=(const GroupIconStore&) = delete;
  ~GroupIconStore() override;

  static GroupIconStore* From(Profile* profile);

  // Null for a group that shows its first letter.
  const GroupIcon* Get(const tab_groups::TabGroupId& group) const;
  // An empty `id` goes back to the first letter.
  void Set(const tab_groups::TabGroupId& group, std::string_view id);

  // `callback` runs when the icon of any group may have changed.
  base::CallbackListSubscription RegisterOnChanged(
      base::RepeatingClosure callback);

  // tab_groups::TabGroupSyncService::Observer:
  void OnInitialized() override;
  void OnWillBeDestroyed() override;
  void OnTabGroupAdded(const tab_groups::SavedTabGroup& group,
                       tab_groups::TriggerSource source) override;
  void OnTabGroupRemoved(const base::Uuid& sync_id,
                         tab_groups::TriggerSource source) override;
  void OnTabGroupMigrated(const tab_groups::SavedTabGroup& new_group,
                          const base::Uuid& old_sync_id,
                          tab_groups::TriggerSource source) override;
  void OnTabGroupLocalIdChanged(
      const base::Uuid& sync_id,
      const std::optional<tab_groups::LocalTabGroupID>& local_id) override;

 private:
  void Save(const std::string& sync_id, std::string_view id);
  // The group is saved now: its icon goes from memory to the pref.
  void SaveUnsaved(const tab_groups::TabGroupId& group,
                   const base::Uuid& sync_id);

  // Both null without saved groups.
  raw_ptr<PrefService> prefs_;
  raw_ptr<tab_groups::TabGroupSyncService> service_;
  std::map<tab_groups::TabGroupId, std::string> unsaved_;
  // The last group removed and its icon, in case it was only turned into a
  // shared one.
  std::pair<std::string, std::string> removed_;
  base::RepeatingClosureList changed_;
};

}  // namespace elvind::tabs

#endif  // ELVIND_TABS_GROUP_ICONS_H_

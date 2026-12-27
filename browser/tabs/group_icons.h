// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The icon a group of tabs can have instead of the first letter of its name
// (ADR 12). Kept in the saved group (SavedTabGroup::elvind_icon()), so it comes
// back with the group after a restart, when it is opened again, in another
// window and, with sync, on the other devices. A group that is not saved
// (incognito) keeps its icon in memory only.

#ifndef ELVIND_TABS_GROUP_ICONS_H_
#define ELVIND_TABS_GROUP_ICONS_H_

#include <map>
#include <optional>
#include <string>
#include <string_view>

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
  // Saved and synced with the group: never change one.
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
  void OnTabGroupUpdated(const tab_groups::SavedTabGroup& group,
                         tab_groups::TriggerSource source) override;
  void OnTabGroupRemoved(const base::Uuid& sync_id,
                         tab_groups::TriggerSource source) override;
  void OnTabGroupLocalIdChanged(
      const base::Uuid& sync_id,
      const std::optional<tab_groups::LocalTabGroupID>& local_id) override;

 private:
  // The group is saved now: its icon goes from memory to the saved group.
  void SaveUnsaved(const tab_groups::TabGroupId& group,
                   const base::Uuid& sync_id);

  // Both null without saved groups.
  raw_ptr<PrefService> prefs_;
  raw_ptr<tab_groups::TabGroupSyncService> service_;
  std::map<tab_groups::TabGroupId, std::string> unsaved_;
  // What Get() found in the saved groups, asked at every paint: the service
  // answers with a copy of the group and all its tabs.
  mutable std::map<tab_groups::TabGroupId, raw_ptr<const GroupIcon>> found_;
  base::RepeatingClosureList changed_;
};

}  // namespace elvind::tabs

#endif  // ELVIND_TABS_GROUP_ICONS_H_

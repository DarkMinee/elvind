// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/tabs/group_icons.h"

#include <algorithm>
#include <memory>

#include "base/i18n/break_iterator.h"
#include "base/uuid.h"
#include "base/values.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/tab_group_sync/tab_group_sync_service_factory.h"
#include "chrome/grit/generated_resources.h"
#include "components/prefs/pref_service.h"
#include "components/saved_tab_groups/public/saved_tab_group.h"
#include "elvind/tabs/tab_appearance.h"
#include "elvind/third_party/lucide/vector_icons.h"

namespace elvind::tabs {

namespace {

constexpr char kUserDataKey[] = "elvind_group_icons";

const GroupIcon* FindIcon(std::string_view id) {
  const base::span<const GroupIcon> icons = GetGroupIcons();
  const auto it = std::ranges::find(icons, id, &GroupIcon::id);
  return it == icons.end() ? nullptr : &*it;
}

}  // namespace

base::span<const GroupIcon> GetGroupIcons() {
  static const GroupIcon kIcons[] = {
      {"work", raw_ref(lucide::kBriefcaseIcon), IDS_ELVIND_GROUP_ICON_WORK},
      {"home", raw_ref(lucide::kHouseIcon), IDS_ELVIND_GROUP_ICON_HOME},
      {"reading", raw_ref(lucide::kBookOpenIcon),
       IDS_ELVIND_GROUP_ICON_READING},
      {"study", raw_ref(lucide::kGraduationCapIcon),
       IDS_ELVIND_GROUP_ICON_STUDY},
      {"shopping", raw_ref(lucide::kShoppingCartIcon),
       IDS_ELVIND_GROUP_ICON_SHOPPING},
      {"travel", raw_ref(lucide::kPlaneIcon), IDS_ELVIND_GROUP_ICON_TRAVEL},
      {"car", raw_ref(lucide::kCarIcon), IDS_ELVIND_GROUP_ICON_CAR},
      {"places", raw_ref(lucide::kMapPinIcon), IDS_ELVIND_GROUP_ICON_PLACES},
      {"music", raw_ref(lucide::kMusicIcon), IDS_ELVIND_GROUP_ICON_MUSIC},
      {"games", raw_ref(lucide::kGamepad2Icon), IDS_ELVIND_GROUP_ICON_GAMES},
      {"movies", raw_ref(lucide::kFilmIcon), IDS_ELVIND_GROUP_ICON_MOVIES},
      {"photos", raw_ref(lucide::kCameraIcon), IDS_ELVIND_GROUP_ICON_PHOTOS},
      {"favorites", raw_ref(lucide::kHeartIcon),
       IDS_ELVIND_GROUP_ICON_FAVORITES},
      {"important", raw_ref(lucide::kStarIcon),
       IDS_ELVIND_GROUP_ICON_IMPORTANT},
      {"code", raw_ref(lucide::kCodeIcon), IDS_ELVIND_GROUP_ICON_CODE},
      {"tools", raw_ref(lucide::kWrenchIcon), IDS_ELVIND_GROUP_ICON_TOOLS},
      {"money", raw_ref(lucide::kWalletIcon), IDS_ELVIND_GROUP_ICON_MONEY},
      {"charts", raw_ref(lucide::kChartColumnIcon),
       IDS_ELVIND_GROUP_ICON_CHARTS},
      {"chat", raw_ref(lucide::kMessageCircleIcon),
       IDS_ELVIND_GROUP_ICON_CHAT},
      {"mail", raw_ref(lucide::kMailIcon), IDS_ELVIND_GROUP_ICON_MAIL},
      {"calendar", raw_ref(lucide::kCalendarIcon),
       IDS_ELVIND_GROUP_ICON_CALENDAR},
      {"food", raw_ref(lucide::kUtensilsIcon), IDS_ELVIND_GROUP_ICON_FOOD},
      {"sport", raw_ref(lucide::kDumbbellIcon), IDS_ELVIND_GROUP_ICON_SPORT},
      {"nature", raw_ref(lucide::kLeafIcon), IDS_ELVIND_GROUP_ICON_NATURE},
  };
  return kIcons;
}

std::u16string_view FirstLetter(std::u16string_view name) {
  base::i18n::BreakIterator letters(
      name, base::i18n::BreakIterator::BREAK_CHARACTER);
  return letters.Init() && letters.Advance() ? name.substr(0, letters.pos())
                                             : std::u16string_view();
}

GroupIconStore::GroupIconStore(PrefService* prefs,
                               tab_groups::TabGroupSyncService* service)
    : prefs_(prefs), service_(service) {
  if (service_) {
    service_->AddObserver(this);
  }
}

GroupIconStore::~GroupIconStore() {
  if (service_) {
    service_->RemoveObserver(this);
  }
}

// static
GroupIconStore* GroupIconStore::From(Profile* profile) {
  if (!profile->GetUserData(&kUserDataKey)) {
    tab_groups::TabGroupSyncService* const service =
        tab_groups::TabGroupSyncServiceFactory::GetForProfile(profile);
    profile->SetUserData(
        &kUserDataKey, std::make_unique<GroupIconStore>(
                           service ? profile->GetPrefs() : nullptr, service));
  }
  return static_cast<GroupIconStore*>(profile->GetUserData(&kUserDataKey));
}

const GroupIcon* GroupIconStore::Get(
    const tab_groups::TabGroupId& group) const {
  if (const auto it = unsaved_.find(group); it != unsaved_.end()) {
    return FindIcon(it->second);
  }
  if (!service_) {
    return nullptr;
  }
  if (const auto it = found_.find(group); it != found_.end()) {
    return it->second;
  }
  const std::optional<tab_groups::SavedTabGroup> saved =
      service_->GetGroup(group);
  const GroupIcon* const icon =
      saved ? FindIcon(saved->elvind_icon().value_or(std::string())) : nullptr;
  found_[group] = icon;
  return icon;
}

void GroupIconStore::Set(const tab_groups::TabGroupId& group,
                         std::string_view id) {
  const std::optional<tab_groups::SavedTabGroup> saved =
      service_ ? service_->GetGroup(group) : std::nullopt;
  if (saved) {
    unsaved_.erase(group);
    service_->UpdateElvindIcon(saved->saved_guid(), std::string(id));
  } else if (id.empty()) {
    unsaved_.erase(group);
  } else {
    unsaved_[group] = std::string(id);
  }
  found_.clear();
  changed_.Notify();
}

base::CallbackListSubscription GroupIconStore::RegisterOnChanged(
    base::RepeatingClosure callback) {
  return changed_.Add(std::move(callback));
}

void GroupIconStore::OnInitialized() {
  // Icons chosen before they were kept in the group (158.0.8127.10702 and
  // earlier) were in a pref, by the sync id of the group.
  const base::DictValue icons = prefs_->GetDict(kGroupIconsPref).Clone();
  if (!icons.empty()) {
    for (const auto [key, icon] : icons) {
      const base::Uuid sync_id = base::Uuid::ParseLowercase(key);
      const std::optional<tab_groups::SavedTabGroup> saved =
          sync_id.is_valid() ? service_->GetGroup(sync_id) : std::nullopt;
      if (saved && !saved->elvind_icon() && icon.is_string()) {
        service_->UpdateElvindIcon(sync_id, icon.GetString());
      }
    }
    prefs_->ClearPref(kGroupIconsPref);
  }
  found_.clear();
  changed_.Notify();
}

void GroupIconStore::OnWillBeDestroyed() {
  service_->RemoveObserver(this);
  service_ = nullptr;
  prefs_ = nullptr;
  found_.clear();
}

void GroupIconStore::OnTabGroupAdded(const tab_groups::SavedTabGroup& group,
                                     tab_groups::TriggerSource source) {
  found_.clear();
  if (group.local_group_id()) {
    SaveUnsaved(*group.local_group_id(), group.saved_guid());
  }
}

void GroupIconStore::OnTabGroupUpdated(const tab_groups::SavedTabGroup& group,
                                       tab_groups::TriggerSource source) {
  // Runs at every change of a tab too: only a new icon is of interest.
  if (!group.local_group_id()) {
    return;
  }
  const auto it = found_.find(*group.local_group_id());
  if (it != found_.end() &&
      it->second != FindIcon(group.elvind_icon().value_or(std::string()))) {
    found_.erase(it);
    changed_.Notify();
  }
}

void GroupIconStore::OnTabGroupRemoved(const base::Uuid& sync_id,
                                       tab_groups::TriggerSource source) {
  found_.clear();
}

void GroupIconStore::OnTabGroupLocalIdChanged(
    const base::Uuid& sync_id,
    const std::optional<tab_groups::LocalTabGroupID>& local_id) {
  found_.clear();
  if (local_id) {
    SaveUnsaved(*local_id, sync_id);
    changed_.Notify();
  }
}

void GroupIconStore::SaveUnsaved(const tab_groups::TabGroupId& group,
                                 const base::Uuid& sync_id) {
  if (const auto it = unsaved_.find(group); it != unsaved_.end()) {
    service_->UpdateElvindIcon(sync_id, it->second);
    unsaved_.erase(it);
  }
}

}  // namespace elvind::tabs

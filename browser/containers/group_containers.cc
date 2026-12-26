// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/containers/group_containers.h"

#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/task/sequenced_task_runner.h"
#include "base/uuid.h"
#include "base/values.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/tab_group_sync/tab_group_sync_service_factory.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "components/saved_tab_groups/public/saved_tab_group.h"
#include "components/saved_tab_groups/public/saved_tab_group_tab.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"
#include "elvind/containers/container_store.h"
#include "elvind/containers/containers.h"
#include "elvind/containers/saved_tab_containers.h"

namespace elvind::containers {

namespace {

constexpr char kUserDataKey[] = "elvind_group_containers";

}  // namespace

GroupContainers::GroupContainers(Profile* profile,
                                 tab_groups::TabGroupSyncService* service)
    : profile_(profile), service_(service) {
  if (service_) {
    service_->AddObserver(this);
    // Also a tab that opens again in another container.
    tabs_subscription_ = ContainerStore::From(profile)->RegisterOnTabsChanged(
        base::BindRepeating(&GroupContainers::RecordAllTabsLater,
                            base::Unretained(this)));
    RecordAllTabsLater();
  }
}

GroupContainers::~GroupContainers() {
  if (service_) {
    service_->RemoveObserver(this);
  }
}

// static
GroupContainers* GroupContainers::From(Profile* profile) {
  if (!ContainerStore::From(profile)) {
    return nullptr;
  }
  if (!profile->GetUserData(&kUserDataKey)) {
    profile->SetUserData(
        &kUserDataKey,
        std::make_unique<GroupContainers>(
            profile,
            tab_groups::TabGroupSyncServiceFactory::GetForProfile(profile)));
  }
  return static_cast<GroupContainers*>(profile->GetUserData(&kUserDataKey));
}

std::string GroupContainers::Get(const tab_groups::TabGroupId& group) const {
  std::string id;
  if (const auto it = unsaved_.find(group); it != unsaved_.end()) {
    id = it->second;
  } else if (service_) {
    if (const std::optional<tab_groups::SavedTabGroup> saved =
            service_->GetGroup(group)) {
      const std::string* const value =
          saved->elvind_container()
              ? &*saved->elvind_container()
              : profile_->GetPrefs()
                    ->GetDict(kGroupsPref)
                    .FindString(saved->saved_guid().AsLowercaseString());
      id = value ? *value : std::string();
    }
  }
  return ContainerStore::From(profile_)->IsUsable(id) ? id : std::string();
}

void GroupContainers::Set(const tab_groups::TabGroupId& group,
                          const std::string& id) {
  const std::optional<tab_groups::SavedTabGroup> saved =
      service_ ? service_->GetGroup(group) : std::nullopt;
  if (!saved) {
    unsaved_[group] = id;
    return;
  }
  unsaved_.erase(group);
  {
    ScopedDictPrefUpdate update(profile_->GetPrefs(), kGroupsPref);
    const std::string key = saved->saved_guid().AsLowercaseString();
    if (id.empty()) {
      update->Remove(key);
    } else {
      update->Set(key, id);
    }
  }
  service_->UpdateElvindContainer(saved->saved_guid(), id);
}

void GroupContainers::OnGroupCreated(
    const tab_groups::TabGroupId& group,
    const std::vector<content::WebContents*>& tabs) {
  if (tabs.empty()) {
    return;
  }
  const std::string id = GetContainerId(tabs.front());
  for (content::WebContents* contents : tabs) {
    if (GetContainerId(contents) != id) {
      return;
    }
  }
  if (!id.empty() && !IsTemporaryId(id)) {
    Set(group, id);
  }
}

bool GroupContainers::IsSaved(const tab_groups::TabGroupId& group) const {
  return service_ && service_->GetGroup(group);
}

void GroupContainers::OnInitialized() {
  RecordAllTabsLater();
}

void GroupContainers::OnWillBeDestroyed() {
  service_->RemoveObserver(this);
  service_ = nullptr;
}

void GroupContainers::OnTabGroupAdded(const tab_groups::SavedTabGroup& group,
                                      tab_groups::TriggerSource source) {
  if (group.local_group_id()) {
    SaveUnsaved(*group.local_group_id(), group.saved_guid());
  }
  RecordTabs(group);
}

void GroupContainers::OnTabGroupUpdated(const tab_groups::SavedTabGroup& group,
                                        tab_groups::TriggerSource source) {
  RecordTabs(group);
  // A tab that another device removed may come back from there.
  if (source == tab_groups::TriggerSource::LOCAL) {
    std::set<base::Uuid> saved_tabs;
    for (const tab_groups::SavedTabGroupTab& tab : group.saved_tabs()) {
      saved_tabs.insert(tab.saved_tab_guid());
    }
    ForgetTabs(group.saved_guid(), saved_tabs);
  }
}

void GroupContainers::OnTabGroupRemoved(const base::Uuid& sync_id,
                                        tab_groups::TriggerSource source) {
  ScopedDictPrefUpdate update(profile_->GetPrefs(), kGroupsPref);
  update->Remove(sync_id.AsLowercaseString());
  if (source == tab_groups::TriggerSource::LOCAL) {
    ForgetTabs(sync_id, {});
  }
}

void GroupContainers::OnTabGroupLocalIdChanged(
    const base::Uuid& sync_id,
    const std::optional<tab_groups::LocalTabGroupID>& local_id) {
  if (local_id) {
    SaveUnsaved(*local_id, sync_id);
  }
  RecordAllTabsLater();
}

void GroupContainers::RecordTabs(const tab_groups::SavedTabGroup& group) {
  // Chosen before there was a sync.
  if (!group.elvind_container()) {
    if (const std::string* const id =
            profile_->GetPrefs()
                ->GetDict(kGroupsPref)
                .FindString(group.saved_guid().AsLowercaseString())) {
      PublishLater(group.saved_guid(), std::nullopt, *id);
    }
  }
  std::set<base::Uuid>& known = known_tabs_[group.saved_guid()];
  for (const tab_groups::SavedTabGroupTab& saved_tab : group.saved_tabs()) {
    known.insert(saved_tab.saved_tab_guid());
    tabs::TabInterface* const tab =
        saved_tab.local_tab_id()
            ? tabs::TabHandle(*saved_tab.local_tab_id()).Get()
            : nullptr;
    const base::Uuid& guid = saved_tab.saved_tab_guid();
    if (tab && tab->GetContents()) {
      // Published only if it changed here: two devices with the same tab open
      // in two containers would go on correcting each other.
      const std::string id = GetContainerId(tab->GetContents());
      if (SetSavedTabContainer(profile_, guid, id) ||
          (!saved_tab.elvind_container() && !id.empty())) {
        PublishLater(group.saved_guid(), guid, id);
      }
    } else if (!tab && saved_tab.elvind_container()) {
      SetSavedTabContainer(profile_, guid, *saved_tab.elvind_container());
    } else if (!tab) {
      // Saved before there was a sync.
      const std::string id =
          GetSavedTabContainer(profile_, guid).value_or(std::string());
      if (!id.empty()) {
        PublishLater(group.saved_guid(), guid, id);
      }
    }
  }
}

void GroupContainers::RecordAllTabs() {
  record_pending_ = false;
  if (service_) {
    for (const tab_groups::SavedTabGroup& group : service_->GetAllGroups()) {
      RecordTabs(group);
    }
  }
}

void GroupContainers::RecordAllTabsLater() {
  if (!std::exchange(record_pending_, true)) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&GroupContainers::RecordAllTabs,
                                  weak_factory_.GetWeakPtr()));
  }
}

void GroupContainers::PublishLater(const base::Uuid& group,
                                   std::optional<base::Uuid> tab,
                                   const std::string& id) {
  if (to_publish_.empty()) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(&GroupContainers::Publish, weak_factory_.GetWeakPtr()));
  }
  to_publish_.insert_or_assign(std::pair(group, std::move(tab)), id);
}

void GroupContainers::Publish() {
  // The service tells its observers, this one too.
  const auto to_publish = std::exchange(to_publish_, {});
  if (!service_) {
    return;
  }
  for (const auto& [key, id] : to_publish) {
    const auto& [group, tab] = key;
    if (tab) {
      service_->UpdateElvindTabContainer(group, *tab, id);
    } else {
      service_->UpdateElvindContainer(group, id);
    }
  }
}

void GroupContainers::ForgetTabs(const base::Uuid& group,
                                 const std::set<base::Uuid>& saved_tabs) {
  const auto it = known_tabs_.find(group);
  if (it == known_tabs_.end()) {
    return;
  }
  for (const base::Uuid& tab : it->second) {
    if (!saved_tabs.contains(tab)) {
      SetSavedTabContainer(profile_, tab, std::string());
    }
  }
  if (saved_tabs.empty()) {
    known_tabs_.erase(it);
  } else {
    it->second = saved_tabs;
  }
}

void GroupContainers::SaveUnsaved(const tab_groups::TabGroupId& group,
                                  const base::Uuid& sync_id) {
  const auto it = unsaved_.find(group);
  if (it == unsaved_.end()) {
    return;
  }
  if (!it->second.empty()) {
    ScopedDictPrefUpdate update(profile_->GetPrefs(), kGroupsPref);
    update->Set(sync_id.AsLowercaseString(), it->second);
    PublishLater(sync_id, std::nullopt, it->second);
  }
  unsaved_.erase(it);
}

}  // namespace elvind::containers

// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/containers/group_containers.h"

#include <memory>
#include <utility>

#include "base/uuid.h"
#include "base/values.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/tab_group_sync/tab_group_sync_service_factory.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "components/saved_tab_groups/public/saved_tab_group.h"
#include "content/public/browser/web_contents.h"
#include "elvind/containers/container_store.h"
#include "elvind/containers/containers.h"

namespace elvind::containers {

namespace {

constexpr char kUserDataKey[] = "elvind_group_containers";

}  // namespace

GroupContainers::GroupContainers(Profile* profile,
                                 tab_groups::TabGroupSyncService* service)
    : profile_(profile), service_(service) {
  if (service_) {
    service_->AddObserver(this);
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
          profile_->GetPrefs()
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
  ScopedDictPrefUpdate update(profile_->GetPrefs(), kGroupsPref);
  const std::string key = saved->saved_guid().AsLowercaseString();
  if (id.empty()) {
    update->Remove(key);
  } else {
    update->Set(key, id);
  }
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

void GroupContainers::OnWillBeDestroyed() {
  service_->RemoveObserver(this);
  service_ = nullptr;
}

void GroupContainers::OnTabGroupAdded(const tab_groups::SavedTabGroup& group,
                                      tab_groups::TriggerSource source) {
  if (group.local_group_id()) {
    SaveUnsaved(*group.local_group_id(), group.saved_guid());
  }
}

void GroupContainers::OnTabGroupRemoved(const base::Uuid& sync_id,
                                        tab_groups::TriggerSource source) {
  ScopedDictPrefUpdate update(profile_->GetPrefs(), kGroupsPref);
  update->Remove(sync_id.AsLowercaseString());
}

void GroupContainers::OnTabGroupLocalIdChanged(
    const base::Uuid& sync_id,
    const std::optional<tab_groups::LocalTabGroupID>& local_id) {
  if (local_id) {
    SaveUnsaved(*local_id, sync_id);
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
  }
  unsaved_.erase(it);
}

}  // namespace elvind::containers

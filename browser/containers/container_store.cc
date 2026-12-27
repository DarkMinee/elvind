// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/containers/container_store.h"

#include <algorithm>
#include <utility>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/task_traits.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "base/uuid.h"
#include "base/values.h"
#include "chrome/grit/generated_resources.h"
#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "components/sync_preferences/pref_service_syncable.h"
#include "components/user_prefs/user_prefs.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/browsing_data_filter_builder.h"
#include "content/public/browser/browsing_data_remover.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "elvind/containers/container_sync.h"
#include "elvind/containers/containers.h"
#include "ui/base/l10n/l10n_util.h"

namespace elvind::containers {

namespace {

constexpr char kUserDataKey[] = "elvind_containers";

// The folders left from the last time are deleted when the start is over.
constexpr base::TimeDelta kDeleteFoldersDelay = base::Seconds(20);

// Waits for the end of one removal of site data.
class RemovalObserver : public content::BrowsingDataRemover::Observer {
 public:
  RemovalObserver(content::BrowsingDataRemover* remover, base::OnceClosure done)
      : remover_(remover), done_(std::move(done)) {
    remover_->AddObserver(this);
  }
  ~RemovalObserver() override { remover_->RemoveObserver(this); }

  void OnBrowsingDataRemoverDone(uint64_t failed_data_types) override {
    base::OnceClosure done = std::move(done_);
    delete this;
    std::move(done).Run();
  }

 private:
  const raw_ptr<content::BrowsingDataRemover> remover_;
  base::OnceClosure done_;
};

// The ids are fixed: on two devices these are the same containers. They are
// those of phase 0: whoever tried it keeps the data.
std::vector<Container> GetInitialContainers() {
  return {
      {"personal", l10n_util::GetStringUTF16(IDS_ELVIND_CONTAINER_PERSONAL),
       "blue", "person"},
      {"work", l10n_util::GetStringUTF16(IDS_ELVIND_CONTAINER_WORK), "orange",
       "work"},
      {"banking", l10n_util::GetStringUTF16(IDS_ELVIND_CONTAINER_BANKING),
       "green", "bank"},
      {"shopping", l10n_util::GetStringUTF16(IDS_ELVIND_CONTAINER_SHOPPING),
       "pink", "shopping"},
  };
}

// The preferences of a profile are always these (pref_service_syncable_util.h,
// that this target cannot use).
sync_preferences::PrefServiceSyncable* GetSyncable(PrefService* prefs) {
  return static_cast<sync_preferences::PrefServiceSyncable*>(prefs);
}

}  // namespace

void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterBooleanPref(kEnabledPref, false);
  registry->RegisterListPref(kListPref);
  registry->RegisterListPref(kDeletedPref);
  registry->RegisterBooleanPref(kClearWithBrowsingDataPref, true);
  registry->RegisterDictionaryPref(kGroupsPref);
  registry->RegisterDictionaryPref(kSavedTabsPref);
  registry->RegisterDictionaryPref(kSitesPref);
  registry->RegisterDictionaryPref(
      kSyncedPref, user_prefs::PrefRegistrySyncable::SYNCABLE_PREF);
  registry->RegisterDictionaryPref(kSyncStatePref);
}

std::vector<Container> ReadContainers(const PrefService* prefs) {
  if (prefs->HasPrefPath(kListPref)) {
    return ParseContainers(prefs->GetList(kListPref));
  }
  return GetInitialContainers();
}

// Says when a tab closes.
class ContainerStore::Tracker : public content::WebContentsObserver {
 public:
  Tracker(ContainerStore* store, content::WebContents* contents, std::string id)
      : content::WebContentsObserver(contents),
        store_(store),
        id_(std::move(id)) {}

  const std::string& id() const { return id_; }

  // content::WebContentsObserver:
  void WebContentsDestroyed() override {
    // Deletes this.
    store_->OnTabGone(web_contents());
  }

 private:
  const raw_ptr<ContainerStore> store_;
  const std::string id_;
};

ContainerStore::ContainerStore(content::BrowserContext* browser_context,
                               PrefService* prefs)
    : browser_context_(browser_context),
      prefs_(prefs),
      containers_(ReadContainers(prefs)),
      site_rules_(ParseSiteRules(prefs->GetDict(kSitesPref))),
      initial_(GetInitialContainers()),
      sync_state_(prefs->GetDict(kSyncStatePref).Clone()) {
  if (!prefs_->HasPrefPath(kSyncStatePref)) {
    // What the user did before there was a sync. What they never touched is
    // left out, so it does not win over the choices made on another device.
    RecordContainers(sync_state_, containers_, initial_, GetFirstSyncTime());
    RecordSiteRules(sync_state_, site_rules_, GetFirstSyncTime());
    if (prefs_->HasPrefPath(kEnabledPref)) {
      RecordEnabled(sync_state_, enabled(), GetFirstSyncTime());
    }
    SaveSyncState();
  }
  // With the names they were saved with, if the language changed since.
  for (Container& container : initial_) {
    const Container* const saved = Find(container.id);
    if (saved && !saved->removed_elsewhere &&
        !sync_state_.FindDictByDottedPath("containers." + container.id)) {
      container = *saved;
    }
  }
  registrar_.Init(prefs_);
  registrar_.Add(kSyncedPref,
                 base::BindRepeating(&ContainerStore::MergeSyncedLater,
                                     base::Unretained(this)));
  GetSyncable(prefs_)->AddObserver(this);
  MergeSyncedLater();

  if (!prefs_->GetList(kDeletedPref).empty()) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE,
        base::BindOnce(&ContainerStore::DeleteFolders,
                       weak_factory_.GetWeakPtr()),
        kDeleteFoldersDelay);
  }
}

ContainerStore::~ContainerStore() {
  GetSyncable(prefs_)->RemoveObserver(this);
}

// static
ContainerStore* ContainerStore::From(content::BrowserContext* browser_context) {
  if (!browser_context || browser_context->IsOffTheRecord() ||
      !base::FeatureList::IsEnabled(kElvindContainers)) {
    return nullptr;
  }
  if (!browser_context->GetUserData(&kUserDataKey)) {
    PrefService* const prefs = user_prefs::UserPrefs::Get(browser_context);
    // The profiles without windows have no such prefs in some tests.
    if (!prefs || !prefs->FindPreference(kListPref)) {
      return nullptr;
    }
    browser_context->SetUserData(
        &kUserDataKey,
        std::make_unique<ContainerStore>(browser_context, prefs));
  }
  return static_cast<ContainerStore*>(
      browser_context->GetUserData(&kUserDataKey));
}

bool ContainerStore::enabled() const {
  return prefs_->GetBoolean(kEnabledPref);
}

void ContainerStore::SetEnabled(bool enabled) {
  if (enabled != this->enabled()) {
    prefs_->SetBoolean(kEnabledPref, enabled);
    if (RecordEnabled(sync_state_, enabled, base::Time::Now())) {
      SaveSyncState();
    }
    changed_.Notify();
  }
}

bool ContainerStore::clear_with_browsing_data() const {
  return prefs_->GetBoolean(kClearWithBrowsingDataPref);
}

void ContainerStore::SetClearWithBrowsingData(bool clear) {
  prefs_->SetBoolean(kClearWithBrowsingDataPref, clear);
}

const Container* ContainerStore::Find(std::string_view id) const {
  if (const auto it = std::ranges::find(containers_, id, &Container::id);
      it != containers_.end()) {
    return &*it;
  }
  for (const auto& container : temporary_) {
    if (container->id == id) {
      return container.get();
    }
  }
  return nullptr;
}

bool ContainerStore::IsUsable(std::string_view id) const {
  return enabled() && Find(id);
}

std::string ContainerStore::Add() {
  if (containers_.size() >= kMaxContainers) {
    return std::string();
  }
  // The first color and the first icon no other container has.
  const auto pick = [this](base::span<const std::string_view> ids,
                           std::string Container::*field) {
    for (std::string_view id : ids) {
      if (!std::ranges::contains(containers_, id, field)) {
        return std::string(id);
      }
    }
    return std::string(base::span(ids)[containers_.size() % ids.size()]);
  };
  std::string id = base::Uuid::GenerateRandomV4().AsLowercaseString();
  containers_.push_back({id,
                         l10n_util::GetStringUTF16(IDS_ELVIND_CONTAINER_NEW),
                         pick(GetColorIds(), &Container::color),
                         pick(GetIconIds(), &Container::icon)});
  Save();
  return id;
}

void ContainerStore::SetName(std::string_view id, std::u16string_view name) {
  if (Container* const container = FindMutable(id)) {
    container->name = CleanName(name);
    if (container->name.empty()) {
      container->name = l10n_util::GetStringUTF16(IDS_ELVIND_CONTAINER_UNNAMED);
    }
    Save();
  }
}

void ContainerStore::SetColor(std::string_view id, std::string_view color) {
  Container* const container = FindMutable(id);
  if (container && IsColor(color)) {
    container->color = std::string(color);
    Save();
  }
}

void ContainerStore::SetIcon(std::string_view id, std::string_view icon) {
  Container* const container = FindMutable(id);
  if (container && IsIcon(icon)) {
    container->icon = std::string(icon);
    Save();
  }
}

std::string ContainerStore::GetContainerForSite(std::string_view site) const {
  const auto it = site_rules_.find(site);
  return it != site_rules_.end() && IsUsable(it->second) ? it->second
                                                         : std::string();
}

void ContainerStore::SetContainerForSite(std::string_view site,
                                         std::string_view id) {
  if (site.empty()) {
    return;
  }
  if (id.empty()) {
    const auto it = site_rules_.find(site);
    if (it == site_rules_.end()) {
      return;
    }
    site_rules_.erase(it);
  } else if (FindMutable(id)) {
    site_rules_.insert_or_assign(std::string(site), std::string(id));
  } else {
    return;
  }
  SaveSiteRules();
}

void ContainerStore::Empty(std::string_view id, base::OnceClosure done) {
  if (!Find(id)) {
    return;
  }
  auto filter = content::BrowsingDataFilterBuilder::Create(
      content::BrowsingDataFilterBuilder::Mode::kPreserve);
  filter->SetStoragePartitionConfig(GetPartitionConfig(browser_context_, id));
  content::BrowsingDataRemover* const remover =
      browser_context_->GetBrowsingDataRemover();
  // Deletes itself.
  auto* const observer = new RemovalObserver(remover, std::move(done));
  remover->RemoveWithFilterAndReply(
      base::Time(), base::Time::Max(),
      content::BrowsingDataRemover::DATA_TYPE_ON_STORAGE_PARTITION &
          ~content::BrowsingDataRemover::DATA_TYPE_AVOID_CLOSING_CONNECTIONS,
      content::BrowsingDataRemover::ORIGIN_TYPE_UNPROTECTED_WEB |
          content::BrowsingDataRemover::ORIGIN_TYPE_PROTECTED_WEB,
      std::move(filter), observer);
}

void ContainerStore::Delete(std::string_view id) {
  const auto it = std::ranges::find(containers_, id, &Container::id);
  if (it == containers_.end()) {
    return;
  }
  const std::string deleted = it->id;
  // First of all: if the browser stops here, the next start goes on.
  {
    ScopedListPrefUpdate update(prefs_, kDeletedPref);
    update->Append(deleted);
  }
  containers_.erase(it);
  if (std::erase_if(site_rules_,
                    [&](const auto& rule) { return rule.second == deleted; })) {
    SaveSiteRules();
  }
  Save();
  DeleteFolder(deleted);
}

void ContainerStore::Keep(std::string_view id) {
  Container* const container = FindMutable(id);
  if (container && container->removed_elsewhere) {
    container->removed_elsewhere = false;
    Save();
  }
}

std::string ContainerStore::CreateTemporary() {
  temporary_.push_back(std::make_unique<Container>(
      CreateTemporaryId(),
      l10n_util::GetStringUTF16(IDS_ELVIND_CONTAINER_TEMPORARY),
      kTemporaryColor, kTemporaryIcon));
  return temporary_.back()->id;
}

void ContainerStore::Track(content::WebContents* contents) {
  std::string id = GetContainerId(contents);
  if (id.empty() || trackers_.contains(contents)) {
    return;
  }
  trackers_[contents] =
      std::make_unique<Tracker>(this, contents, std::move(id));
  tabs_changed_.Notify();
}

std::vector<content::WebContents*> ContainerStore::GetTabs(
    std::string_view id) const {
  std::vector<content::WebContents*> tabs;
  for (const auto& [contents, tracker] : trackers_) {
    if (tracker->id() == id) {
      tabs.push_back(contents);
    }
  }
  return tabs;
}

std::vector<content::WebContents*> ContainerStore::GetAllTabs() const {
  std::vector<content::WebContents*> tabs;
  for (const auto& [contents, tracker] : trackers_) {
    tabs.push_back(contents);
  }
  return tabs;
}

base::CallbackListSubscription ContainerStore::RegisterOnChanged(
    base::RepeatingClosure callback) {
  return changed_.Add(std::move(callback));
}

base::CallbackListSubscription ContainerStore::RegisterOnSynced(
    base::RepeatingClosure callback) {
  return synced_.Add(std::move(callback));
}

base::CallbackListSubscription ContainerStore::RegisterOnTabsChanged(
    base::RepeatingClosure callback) {
  return tabs_changed_.Add(std::move(callback));
}

void ContainerStore::OnIsSyncingChanged() {
  sent_ = false;
  if (GetSyncable(prefs_)->IsSyncing()) {
    MergeSyncedLater();
  }
}

Container* ContainerStore::FindMutable(std::string_view id) {
  const auto it = std::ranges::find(containers_, id, &Container::id);
  return it == containers_.end() ? nullptr : &*it;
}

void ContainerStore::Save() {
  prefs_->SetList(kListPref, ContainersToValue(containers_));
  RecordChanges();
  changed_.Notify();
}

void ContainerStore::SaveSiteRules() {
  prefs_->SetDict(kSitesPref, SiteRulesToValue(site_rules_));
  RecordChanges();
  changed_.Notify();
}

void ContainerStore::RecordChanges() {
  const base::Time now = base::Time::Now();
  const bool containers_changed =
      RecordContainers(sync_state_, containers_, initial_, now);
  if (RecordSiteRules(sync_state_, site_rules_, now) || containers_changed) {
    SaveSyncState();
  }
}

void ContainerStore::SaveSyncState() {
  prefs_->SetDict(kSyncStatePref, sync_state_.Clone());
  // Also when it is the same: when the sync starts, Chromium sends only what is
  // written from then on.
  prefs_->SetDict(kSyncedPref, sync_state_.Clone());
}

void ContainerStore::MergeSyncedLater() {
  if (!std::exchange(merge_pending_, true)) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&ContainerStore::MergeSynced,
                                  weak_factory_.GetWeakPtr()));
  }
}

void ContainerStore::MergeSynced() {
  merge_pending_ = false;
  const base::DictValue& synced = prefs_->GetDict(kSyncedPref);
  base::DictValue merged = MergeSyncState(sync_state_, synced);
  const bool news_here = merged != sync_state_;
  const bool news_there = merged != synced;
  if (news_here) {
    sync_state_ = std::move(merged);
    ApplySyncState();
  }
  // The first time that this device syncs, the others may have nothing yet.
  if (news_here || news_there ||
      (!sync_state_.empty() && GetSyncable(prefs_)->IsSyncing() &&
       !std::exchange(sent_, true))) {
    SaveSyncState();
  }
}

void ContainerStore::ApplySyncState() {
  std::vector<Container> containers =
      GetSyncedContainers(sync_state_, initial_);
  // Those another device deleted: with their data, or their open tabs, they
  // wait for the user.
  std::vector<std::string> removed;
  for (const Container& container : containers_) {
    if (!std::ranges::contains(containers, container.id, &Container::id)) {
      removed.push_back(container.id);
      containers.push_back(container);
      containers.back().removed_elsewhere = true;
    }
  }
  SiteRules site_rules = GetSyncedSiteRules(sync_state_);
  // A device where the switch was never used follows the others when they turn
  // it on. Never off: that would close tabs here.
  const bool turn_on = !prefs_->HasPrefPath(kEnabledPref) &&
                       GetSyncedEnabled(sync_state_).value_or(false);
  if (turn_on) {
    prefs_->SetBoolean(kEnabledPref, true);
  }
  const bool changed =
      turn_on || containers != containers_ || site_rules != site_rules_;
  if (containers != containers_) {
    containers_ = std::move(containers);
    prefs_->SetList(kListPref, ContainersToValue(containers_));
  }
  if (site_rules != site_rules_) {
    site_rules_ = std::move(site_rules);
    prefs_->SetDict(kSitesPref, SiteRulesToValue(site_rules_));
  }
  if (changed) {
    changed_.Notify();
    synced_.Notify();
  }
  for (const std::string& id : removed) {
    DeleteIfUnused(id);
  }
}

void ContainerStore::DeleteIfUnused(const std::string& id) {
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&base::PathExists,
                     GetStoragePath(browser_context_->GetPath(), id)),
      base::BindOnce(
          [](base::WeakPtr<ContainerStore> store, const std::string& id,
             bool has_data) {
            const Container* const container =
                store ? store->Find(id) : nullptr;
            if (container && container->removed_elsewhere && !has_data &&
                store->GetTabs(id).empty()) {
              store->Delete(id);
            }
          },
          weak_factory_.GetWeakPtr(), id));
}

void ContainerStore::OnTabGone(content::WebContents* contents) {
  const auto it = trackers_.find(contents);
  const std::string id = it->second->id();
  trackers_.erase(it);
  tabs_changed_.Notify();
  if (IsTemporaryId(id)) {
    // Later: a tab that changes window or container may be on its way.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&ContainerStore::RemoveTemporaryIfUnused,
                                  weak_factory_.GetWeakPtr(), id));
  }
}

void ContainerStore::RemoveTemporaryIfUnused(const std::string& id) {
  if (!Find(id) || !GetTabs(id).empty() ||
      browser_context_->ShutdownStarted()) {
    return;
  }
  Empty(id, base::DoNothing());
  std::erase_if(temporary_,
                [&](const auto& container) { return container->id == id; });
}

void ContainerStore::DeleteFolders() {
  std::vector<std::string> ids;
  for (const base::Value& id : prefs_->GetList(kDeletedPref)) {
    if (id.is_string()) {
      ids.push_back(id.GetString());
    }
  }
  for (const std::string& id : ids) {
    DeleteFolder(id);
  }
}

void ContainerStore::DeleteFolder(const std::string& id) {
  // The id becomes a path: never one that could lead elsewhere, or to the data
  // of a container that is there.
  if (!IsValidId(id) || IsTemporaryId(id) || Find(id)) {
    OnFolderDeleted(id, /*gone=*/true);
    return;
  }
  const base::FilePath folder =
      GetStoragePath(browser_context_->GetPath(), id).DirName();
  // A partition used since the start keeps its folder, emptied, until the next.
  browser_context_->AsyncObliterateStoragePartition(
      GetPartitionDomain(id), base::DoNothing(),
      base::BindOnce(
          [](base::WeakPtr<ContainerStore> store, const std::string& id,
             const base::FilePath& folder) {
            base::ThreadPool::PostTaskAndReplyWithResult(
                FROM_HERE, {base::MayBlock(), base::TaskPriority::BEST_EFFORT},
                base::BindOnce(
                    [](const base::FilePath& folder) {
                      return !base::PathExists(folder);
                    },
                    folder),
                base::BindOnce(&ContainerStore::OnFolderDeleted, store, id));
          },
          weak_factory_.GetWeakPtr(), id, folder));
}

void ContainerStore::OnFolderDeleted(const std::string& id, bool gone) {
  if (gone) {
    ScopedListPrefUpdate update(prefs_, kDeletedPref);
    update->EraseValue(base::Value(id));
  }
}

}  // namespace elvind::containers

// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The containers of a profile (ADR 16): the list the user made, kept in the
// preferences, the temporary ones, kept in memory, and the tabs that are in
// each.

#ifndef ELVIND_CONTAINERS_CONTAINER_STORE_H_
#define ELVIND_CONTAINERS_CONTAINER_STORE_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/supports_user_data.h"
#include "base/values.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/sync_preferences/pref_service_syncable_observer.h"
#include "elvind/containers/container_list.h"
#include "elvind/containers/site_rules.h"
#include "url/gurl.h"

class PrefService;

namespace content {
class BrowserContext;
class WebContents;
}  // namespace content

namespace user_prefs {
class PrefRegistrySyncable;
}

namespace elvind::containers {

inline constexpr char kEnabledPref[] = "elvind.containers.enabled";
inline constexpr char kListPref[] = "elvind.containers.list";
// Ids of deleted containers whose folder may still be there.
inline constexpr char kDeletedPref[] = "elvind.containers.deleted";
inline constexpr char kClearWithBrowsingDataPref[] =
    "elvind.containers.clear_with_browsing_data";
// Container of the new tabs of a saved group, by the sync id of the group.
inline constexpr char kGroupsPref[] = "elvind.containers.groups";
// Container of each tab of the saved groups, by the sync id of the tab.
inline constexpr char kSavedTabsPref[] = "elvind.containers.saved_tabs";
// The sites that always open in a container (site_rules.h).
inline constexpr char kSitesPref[] = "elvind.containers.sites";
// The containers as the devices of the sync chain exchange them
// (container_sync.h): the first is the one that is synced, and changes when
// another device writes it; the second is what this device has seen so far. The
// other preferences are only of this device.
inline constexpr char kSyncedPref[] = "elvind.containers.synced";
inline constexpr char kSyncStatePref[] = "elvind.containers.sync_state";

void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry);

// The containers in `prefs`: until the user changes them, the four that there
// are at the first start.
std::vector<Container> ReadContainers(const PrefService* prefs);

class ContainerStore : public base::SupportsUserData::Data,
                       public sync_preferences::PrefServiceSyncableObserver {
 public:
  ContainerStore(content::BrowserContext* browser_context, PrefService* prefs);
  ContainerStore(const ContainerStore&) = delete;
  ContainerStore& operator=(const ContainerStore&) = delete;
  ~ContainerStore() override;

  // Null in incognito and with the feature off.
  static ContainerStore* From(content::BrowserContext* browser_context);

  // The switch in Settings: off until the user turns it on, there or in the
  // first run.
  bool enabled() const;
  void SetEnabled(bool enabled);

  // Whether "Delete browsing data" covers the containers.
  bool clear_with_browsing_data() const;
  void SetClearWithBrowsingData(bool clear);

  // The list, without the temporary containers. Also while they are off.
  const std::vector<Container>& containers() const { return containers_; }

  // Null if there is no such container. Finds the temporary ones too.
  const Container* Find(std::string_view id) const;

  // Whether a tab can open in the container `id` now.
  bool IsUsable(std::string_view id) const;

  // These do nothing for an unknown id. Add() returns the id, empty if there
  // are too many already.
  std::string Add();
  void SetName(std::string_view id, std::u16string_view name);
  void SetColor(std::string_view id, std::string_view color);
  void SetIcon(std::string_view id, std::string_view icon);

  // The sites that always open in a container.
  const SiteRules& site_rules() const { return site_rules_; }
  // The container `site`, from GetSite(), always opens in. Empty if in none, or
  // if it cannot be used now.
  std::string GetContainerForSite(std::string_view site) const;
  // An empty `id` removes the rule. A temporary container cannot have rules.
  void SetContainerForSite(std::string_view site, std::string_view id);

  // Removes all the site data of a container; `done` runs after that.
  void Empty(std::string_view id, base::OnceClosure done);

  // Forgets the container, with its rules, and deletes its folder. Its tabs
  // must be closed.
  void Delete(std::string_view id);

  // For a container that another device deleted (Container::removed_elsewhere):
  // it comes back on all the devices.
  void Keep(std::string_view id);

  // A container in memory, gone with its last tab.
  std::string CreateTemporary();

  // Tells which tabs are in a container. To be called for every new tab.
  void Track(content::WebContents* contents);
  std::vector<content::WebContents*> GetTabs(std::string_view id) const;
  // Of all the containers.
  std::vector<content::WebContents*> GetAllTabs() const;

  // The tabs closed by the switch, that come back if it is turned on again
  // before the browser closes.
  struct ClosedTab {
    std::string container_id;
    GURL url;
    bool pinned;
  };
  void set_closed_tabs(std::vector<ClosedTab> tabs) {
    closed_tabs_ = std::move(tabs);
  }
  std::vector<ClosedTab> TakeClosedTabs() {
    return std::exchange(closed_tabs_, {});
  }

  // Runs when the list, or the switch, has changed.
  base::CallbackListSubscription RegisterOnChanged(
      base::RepeatingClosure callback);
  // Runs when what changed came from another device, after the above.
  base::CallbackListSubscription RegisterOnSynced(
      base::RepeatingClosure callback);
  // Runs when a tab in a container has opened or closed.
  base::CallbackListSubscription RegisterOnTabsChanged(
      base::RepeatingClosure callback);

  // sync_preferences::PrefServiceSyncableObserver:
  void OnIsSyncingChanged() override;

 private:
  class Tracker;

  Container* FindMutable(std::string_view id);
  void Save();
  void SaveSiteRules();
  // Writes for the other devices what changed on this one.
  void RecordChanges();
  void SaveSyncState();
  // Merges what the other devices wrote. Always later: Chromium does not send
  // what is written while a change comes in.
  void MergeSyncedLater();
  void MergeSynced();
  void ApplySyncState();
  // Deletes a container that another device deleted, if there is nothing of it
  // here.
  void DeleteIfUnused(const std::string& id);
  void OnTabGone(content::WebContents* contents);
  void RemoveTemporaryIfUnused(const std::string& id);
  // Deletes the folders of kDeletedPref.
  void DeleteFolders();
  void DeleteFolder(const std::string& id);
  void OnFolderDeleted(const std::string& id, bool gone);

  const raw_ptr<content::BrowserContext> browser_context_;
  const raw_ptr<PrefService> prefs_;
  std::vector<Container> containers_;
  std::vector<std::unique_ptr<Container>> temporary_;
  SiteRules site_rules_;
  // The containers of the first start, for GetSyncedContainers().
  std::vector<Container> initial_;
  base::DictValue sync_state_;
  PrefChangeRegistrar registrar_;
  bool merge_pending_ = false;
  // Whether the state was written since the sync last started.
  bool sent_ = false;
  std::map<content::WebContents*, std::unique_ptr<Tracker>> trackers_;
  std::vector<ClosedTab> closed_tabs_;
  base::RepeatingClosureList changed_;
  base::RepeatingClosureList synced_;
  base::RepeatingClosureList tabs_changed_;
  base::WeakPtrFactory<ContainerStore> weak_factory_{this};
};

}  // namespace elvind::containers

#endif  // ELVIND_CONTAINERS_CONTAINER_STORE_H_

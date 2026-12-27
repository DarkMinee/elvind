// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/containers/saved_tab_containers.h"

#include <algorithm>
#include <set>

#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "components/saved_tab_groups/public/saved_tab_group.h"
#include "components/saved_tab_groups/public/saved_tab_group_tab.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"
#include "elvind/containers/container_store.h"
#include "elvind/containers/containers.h"
#include "url/gurl.h"

namespace elvind::containers {

namespace {

// Empty for none. Also with the feature off.
std::string ReadContainer(Profile* profile, const base::Uuid& saved_tab) {
  const PrefService* const prefs = profile->GetPrefs();
  if (!prefs->FindPreference(kSavedTabsPref)) {
    return std::string();
  }
  const std::string* const id =
      prefs->GetDict(kSavedTabsPref).FindString(saved_tab.AsLowercaseString());
  return id ? *id : std::string();
}

bool IsOpen(const tab_groups::SavedTabGroupTab& saved_tab) {
  return saved_tab.local_tab_id() &&
         tabs::TabHandle(*saved_tab.local_tab_id()).Get();
}

// A closed tab opens in the last container any device gave it; an open one is
// where it is.
std::string ReadContainer(Profile* profile,
                          const tab_groups::SavedTabGroupTab& saved_tab) {
  return saved_tab.elvind_container() && !IsOpen(saved_tab)
             ? *saved_tab.elvind_container()
             : ReadContainer(profile, saved_tab.saved_tab_guid());
}

bool CanOpenIn(Profile* profile, const std::string& id) {
  if (id.empty()) {
    return true;
  }
  const ContainerStore* const store = ContainerStore::From(profile);
  return store && store->IsUsable(id);
}

}  // namespace

std::optional<std::string> GetSavedTabContainer(Profile* profile,
                                                const base::Uuid& saved_tab) {
  return ContainerStore::From(profile)
             ? std::make_optional(ReadContainer(profile, saved_tab))
             : std::nullopt;
}

std::optional<std::string> GetSavedTabContainer(
    Profile* profile,
    const tab_groups::SavedTabGroupTab& saved_tab) {
  return ContainerStore::From(profile)
             ? std::make_optional(ReadContainer(profile, saved_tab))
             : std::nullopt;
}

bool SetSavedTabContainer(Profile* profile,
                          const base::Uuid& saved_tab,
                          const std::string& id) {
  if (ReadContainer(profile, saved_tab) == id) {
    return false;
  }
  ScopedDictPrefUpdate update(profile->GetPrefs(), kSavedTabsPref);
  if (id.empty()) {
    update->Remove(saved_tab.AsLowercaseString());
  } else {
    update->Set(saved_tab.AsLowercaseString(), id);
  }
  return true;
}

bool CanOpenSavedTab(Profile* profile, const base::Uuid& saved_tab) {
  return CanOpenIn(profile, ReadContainer(profile, saved_tab));
}

bool CanOpenSavedTab(Profile* profile,
                     const tab_groups::SavedTabGroupTab& saved_tab) {
  return CanOpenIn(profile, ReadContainer(profile, saved_tab));
}

bool IsSavedTabMissing(Profile* profile,
                       const tab_groups::SavedTabGroupTab& saved_tab) {
  return !IsOpen(saved_tab) && !ReadContainer(profile, saved_tab).empty();
}

size_t CountMissingTabs(Profile* profile,
                        const tab_groups::SavedTabGroup& group) {
  return std::ranges::count_if(group.saved_tabs(), [&](const auto& tab) {
    return IsSavedTabMissing(profile, tab);
  });
}

int GetSavedIndex(Profile* profile,
                  const tab_groups::SavedTabGroup& group,
                  int index,
                  std::optional<tab_groups::LocalTabID> moved) {
  if (!CountMissingTabs(profile, group)) {
    return index;
  }
  int saved_index = 0;
  int open = 0;
  for (const tab_groups::SavedTabGroupTab& tab : group.saved_tabs()) {
    if (moved && tab.local_tab_id() == moved) {
      continue;
    }
    if (open == index) {
      break;
    }
    if (!IsSavedTabMissing(profile, tab)) {
      ++open;
    }
    ++saved_index;
  }
  return saved_index;
}

bool IsLastOpenTab(Profile* profile,
                   const tab_groups::SavedTabGroup& group,
                   const tab_groups::LocalTabID& tab) {
  return std::ranges::all_of(group.saved_tabs(), [&](const auto& saved_tab) {
    return saved_tab.local_tab_id() == tab ||
           IsSavedTabMissing(profile, saved_tab);
  });
}

bool KeepSavedTab(content::WebContents* contents) {
  const std::string id = GetContainerId(contents);
  if (id.empty() || IsTemporaryId(id)) {
    return false;
  }
  const ContainerStore* const store =
      ContainerStore::From(contents->GetBrowserContext());
  return store && !store->enabled();
}

bool HasContainers(Profile* profile,
                   const tab_groups::SavedTabGroup& group,
                   const std::vector<tabs::TabInterface*>& tabs) {
  return std::ranges::any_of(group.saved_tabs(),
                             [&](const auto& tab) {
                               return !ReadContainer(profile, tab).empty();
                             }) ||
         std::ranges::any_of(tabs, [](tabs::TabInterface* tab) {
           return !GetContainerId(tab->GetContents()).empty();
         });
}

std::map<tabs::TabInterface*, base::Uuid> MatchSavedTabs(
    Profile* profile,
    const tab_groups::SavedTabGroup& group,
    const std::vector<tabs::TabInterface*>& tabs) {
  std::map<tabs::TabInterface*, base::Uuid> matches;
  std::set<base::Uuid> used;
  // First the same page in the same container, then any page in the same
  // container. Last, a page saved without its container, as after a crash.
  for (const auto& [same_url, same_container] :
       {std::pair(true, true), std::pair(false, true),
        std::pair(true, false)}) {
    for (tabs::TabInterface* tab : tabs) {
      if (matches.contains(tab)) {
        continue;
      }
      const std::string id = GetContainerId(tab->GetContents());
      const GURL& url = tab->GetContents()->GetVisibleURL();
      for (const tab_groups::SavedTabGroupTab& saved_tab : group.saved_tabs()) {
        const base::Uuid& guid = saved_tab.saved_tab_guid();
        const std::string saved_id = ReadContainer(profile, saved_tab);
        if (used.contains(guid) || (same_url && saved_tab.url() != url) ||
            (same_container ? saved_id != id : !saved_id.empty())) {
          continue;
        }
        if (!same_container) {
          SetSavedTabContainer(profile, guid, id);
        }
        matches.emplace(tab, guid);
        used.insert(guid);
        break;
      }
    }
  }
  return matches;
}

}  // namespace elvind::containers

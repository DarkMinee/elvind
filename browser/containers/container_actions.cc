// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/containers/container_actions.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/tab_group_sync/tab_group_sync_service_factory.h"
#include "chrome/browser/ui/browser_tabstrip.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/profile_browser_collection.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/tabs/saved_tab_groups/saved_tab_group_utils.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_group_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/webui_url_constants.h"
#include "components/saved_tab_groups/public/saved_tab_group.h"
#include "components/saved_tab_groups/public/saved_tab_group_tab.h"
#include "components/saved_tab_groups/public/tab_group_sync_service.h"
#include "components/tabs/public/tab_group.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/reload_type.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_user_data.h"
#include "content/public/common/referrer.h"
#include "elvind/containers/container_menu_model.h"
#include "elvind/containers/container_store.h"
#include "elvind/containers/containers.h"
#include "elvind/containers/group_containers.h"
#include "elvind/containers/saved_tab_containers.h"
#include "elvind/containers/site_exceptions.h"
#include "elvind/containers/site_rules.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/window_open_disposition.h"
#include "url/gurl.h"

namespace elvind::containers {

namespace {

constexpr base::TimeDelta kOpenBesideInterval = base::Seconds(2);

// Where a page opens again when it changes container.
GURL GetUrlToReopen(content::WebContents* contents) {
  const GURL& url = contents->GetVisibleURL();
  return url.SchemeIsHTTPOrHTTPS() ? url : GURL(chrome::kChromeUINewTabURL);
}

// The same tab with other contents, as when it is put to sleep: it keeps its
// place, its group and the rest, and the line on it stretches.
void ReplaceContents(BrowserWindowInterface* browser,
                     tabs::TabInterface* tab,
                     const GURL& url,
                     const std::string& id) {
  Profile* const profile = browser->GetProfile();
  TabStripModel* const tab_strip = browser->GetTabStripModel();
  content::WebContents* const old_contents = tab->GetContents();
  content::WebContents::CreateParams create_params(
      profile, CreateSiteInstance(profile, id, url));
  create_params.initially_hidden =
      old_contents->GetVisibility() == content::Visibility::HIDDEN;
  std::unique_ptr<content::WebContents> new_contents =
      content::WebContents::Create(create_params);
  content::WebContents* const contents = new_contents.get();
  SiteExceptions::Add(contents, url);
  std::unique_ptr<content::WebContents> deleted =
      tab_strip->DiscardWebContents(old_contents, std::move(new_contents));
  deleted.reset();
  contents->GetController().LoadURL(url, content::Referrer(),
                                    ui::PAGE_TRANSITION_LINK, std::string());
  if (tab_strip->GetActiveWebContents() == contents) {
    contents->Focus();
  }
}

// Whether a page can stay while a site it leads to opens beside. Not twice in a
// moment: a page cannot fill the window with tabs after one click.
class LastOpenedBeside : public content::WebContentsUserData<LastOpenedBeside> {
 public:
  ~LastOpenedBeside() override = default;

  bool Update() {
    const base::TimeTicks now = base::TimeTicks::Now();
    const bool may_open = time_.is_null() || now - time_ > kOpenBesideInterval;
    time_ = now;
    return may_open;
  }

 private:
  explicit LastOpenedBeside(content::WebContents* contents)
      : content::WebContentsUserData<LastOpenedBeside>(*contents) {}

  friend WebContentsUserData;
  WEB_CONTENTS_USER_DATA_KEY_DECL();

  base::TimeTicks time_;
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(LastOpenedBeside);

bool MayOpenBeside(content::WebContents* contents) {
  LastOpenedBeside::CreateForWebContents(contents);
  return LastOpenedBeside::FromWebContents(contents)->Update();
}

// Closes `tabs` without asking their pages, and without a trace among the
// closed tabs. A window all of whose tabs close stays open with a new tab.
void CloseTabs(const std::vector<content::WebContents*>& tabs) {
  std::vector<base::WeakPtr<content::WebContents>> to_close;
  for (content::WebContents* contents : tabs) {
    to_close.push_back(contents->GetWeakPtr());
  }
  for (const auto& contents : to_close) {
    tabs::TabInterface* const tab =
        contents ? tabs::TabInterface::MaybeGetFromContents(contents.get())
                 : nullptr;
    BrowserWindowInterface* const browser =
        tab ? tab->GetBrowserWindowInterface() : nullptr;
    if (!browser) {
      continue;
    }
    TabStripModel* const tab_strip = browser->GetTabStripModel();
    if (tab_strip->count() == 1 &&
        browser->GetType() == BrowserWindowInterface::Type::TYPE_NORMAL) {
      chrome::AddTabAt(browser, GURL(), -1, /*foreground=*/true);
    }
    tab_strip->DetachAndDeleteWebContentsAt(tab_strip->GetIndexOfTab(tab));
  }
}

void DeleteNow(base::WeakPtr<Profile> profile, const std::string& id) {
  ContainerStore* const store =
      profile ? ContainerStore::From(profile.get()) : nullptr;
  if (store) {
    CloseTabs(store->GetTabs(id));
    store->Delete(id);
  }
}

void TurnOffNow(base::WeakPtr<Profile> profile) {
  ContainerStore* const store =
      profile ? ContainerStore::From(profile.get()) : nullptr;
  if (!store) {
    return;
  }
  std::vector<ContainerStore::ClosedTab> closed;
  const std::vector<content::WebContents*> tabs = store->GetAllTabs();
  for (content::WebContents* contents : tabs) {
    const std::string id = GetContainerId(contents);
    tabs::TabInterface* const tab =
        tabs::TabInterface::MaybeGetFromContents(contents);
    // The saved groups keep their own (saved_tab_containers.h).
    if (tab && !IsTemporaryId(id) &&
        !(tab->GetGroup() &&
          GroupContainers::From(profile.get())->IsSaved(*tab->GetGroup()))) {
      closed.push_back({id, GetUrlToReopen(contents), tab->IsPinned()});
    }
  }
  // Before the tabs close: so the saved groups know they must keep them.
  store->SetEnabled(false);
  CloseTabs(tabs);
  store->set_closed_tabs(std::move(closed));
}

void ReopenLater(base::WeakPtr<content::WebContents> contents,
                 const std::string& id) {
  tabs::TabInterface* const tab =
      contents ? tabs::TabInterface::MaybeGetFromContents(contents.get())
               : nullptr;
  if (tab) {
    Reopen(tab, id);
  }
}

}  // namespace

void OpenNewTab(BrowserWindowInterface* browser, const std::string& id) {
  NavigateParams params(browser, GURL(chrome::kChromeUINewTabURL),
                        ui::PAGE_TRANSITION_TYPED);
  params.disposition = WindowOpenDisposition::kNewForegroundTab;
  params.elvind_container = id;
  Navigate(&params);
}

bool CanReopen(tabs::TabInterface* tab) {
  content::WebContents* const contents = tab->GetContents();
  return contents && IsContainerUrl(contents->GetVisibleURL());
}

void Reopen(tabs::TabInterface* tab, const std::string& id) {
  BrowserWindowInterface* const browser = tab->GetBrowserWindowInterface();
  content::WebContents* const old_contents = tab->GetContents();
  if (!browser || !CanReopen(tab) || GetContainerId(old_contents) == id) {
    return;
  }
  const GURL url = GetUrlToReopen(old_contents);
  TabStripModel* const tab_strip = browser->GetTabStripModel();

  // A page that asks before it closes must be able to, and a tab put to sleep
  // would stay marked as such: a new tab next to them, then they close.
  if (old_contents->NeedToFireBeforeUnloadOrUnloadEvents() ||
      old_contents->WasDiscarded()) {
    NavigateParams params(browser, url, ui::PAGE_TRANSITION_LINK);
    params.disposition = tab->IsActivated()
                             ? WindowOpenDisposition::kNewForegroundTab
                             : WindowOpenDisposition::kNewBackgroundTab;
    params.tabstrip_index = tab_strip->GetIndexOfTab(tab) + 1;
    params.group = tab->GetGroup();
    if (tab->IsPinned()) {
      params.tabstrip_add_types |= AddTabTypes::ADD_PINNED;
    }
    params.elvind_container = id;
    Navigate(&params);
    const int old_index = tab_strip->GetIndexOfWebContents(old_contents);
    if (old_index != TabStripModel::kNoTab) {
      tab_strip->CloseWebContentsAt(old_index,
                                    TabCloseTypes::CLOSE_USER_GESTURE);
    }
    return;
  }

  ReplaceContents(browser, tab, url, id);
}

bool CanMove(content::WebContents* contents) {
  tabs::TabInterface* const tab =
      tabs::TabInterface::MaybeGetFromContents(contents);
  BrowserWindowInterface* const browser =
      tab ? tab->GetBrowserWindowInterface() : nullptr;
  return browser &&
         browser->GetType() == BrowserWindowInterface::Type::TYPE_NORMAL;
}

void MoveToContainer(content::WebContents* contents,
                     const GURL& url,
                     const std::string& id,
                     bool keep_page) {
  if (!CanMove(contents)) {
    return;
  }
  tabs::TabInterface* const tab =
      tabs::TabInterface::MaybeGetFromContents(contents);
  BrowserWindowInterface* const browser = tab->GetBrowserWindowInterface();
  const GURL& page = contents->GetLastCommittedURL();
  const bool empty = contents->GetController().GetEntryCount() <= 1 &&
                     !page.SchemeIsHTTPOrHTTPS() &&
                     (page.IsAboutBlank() || IsContainerUrl(page));
  if (empty || !keep_page || !MayOpenBeside(contents)) {
    ReplaceContents(browser, tab, url, id);
    return;
  }
  NavigateParams params(browser, url, ui::PAGE_TRANSITION_LINK);
  params.disposition = tab->IsActivated()
                           ? WindowOpenDisposition::kNewForegroundTab
                           : WindowOpenDisposition::kNewBackgroundTab;
  params.tabstrip_index = browser->GetTabStripModel()->GetIndexOfTab(tab) + 1;
  params.group = tab->GetGroup();
  params.elvind_container = id;
  Navigate(&params);
}

std::unique_ptr<ui::SimpleMenuModel> CreateReopenMenu(tabs::TabInterface* tab) {
  if (!CanReopen(tab)) {
    return nullptr;
  }
  content::WebContents* const contents = tab->GetContents();
  const std::string id = GetContainerId(contents);
  ContainerMenuModel::Options options{.none = true, .without = id};
  if (!id.empty() && !IsTemporaryId(id)) {
    options.site = GetSite(contents->GetVisibleURL());
  }
  auto menu = std::make_unique<ContainerMenuModel>(
      contents->GetBrowserContext(), options,
      // Later: the menu belongs to the tab whose contents are replaced.
      base::BindOnce(
          [](base::WeakPtr<content::WebContents> contents,
             const std::string& id) {
            base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
                FROM_HERE, base::BindOnce(&ReopenLater, contents, id));
          },
          contents->GetWeakPtr()));
  return menu->GetItemCount() ? std::move(menu) : nullptr;
}

std::unique_ptr<ui::SimpleMenuModel> CreateNewTabMenu(
    BrowserWindowInterface* browser) {
  auto menu = std::make_unique<ContainerMenuModel>(
      browser->GetProfile(), ContainerMenuModel::Options(),
      base::BindOnce(&OpenNewTab, base::Unretained(browser)));
  return menu->GetItemCount() ? std::move(menu) : nullptr;
}

void DeleteContainer(Profile* profile, const std::string& id) {
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&DeleteNow, profile->GetWeakPtr(), id));
}

void TurnOff(Profile* profile) {
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&TurnOffNow, profile->GetWeakPtr()));
}

void OpenMissingTabs(Profile* profile) {
  tab_groups::TabGroupSyncService* const service =
      tab_groups::TabGroupSyncServiceFactory::GetForProfile(profile);
  if (!service) {
    return;
  }
  for (const tab_groups::SavedTabGroup& group : service->GetAllGroups()) {
    BrowserWindowInterface* const browser =
        group.local_group_id()
            ? tab_groups::SavedTabGroupUtils::GetBrowserWithTabGroupId(
                  *group.local_group_id())
            : nullptr;
    if (!browser) {
      continue;
    }
    TabStripModel* const tab_strip = browser->GetTabStripModel();
    int index = 0;
    for (const tab_groups::SavedTabGroupTab& saved_tab : group.saved_tabs()) {
      const base::Uuid& guid = saved_tab.saved_tab_guid();
      if (!IsSavedTabMissing(profile, saved_tab)) {
        ++index;
        continue;
      }
      if (!CanOpenSavedTab(profile, saved_tab)) {
        continue;
      }
      NavigateParams params(browser,
                            saved_tab.url().SchemeIsHTTPOrHTTPS()
                                ? saved_tab.url()
                                : GURL(chrome::kChromeUINewTabURL),
                            ui::PAGE_TRANSITION_LINK);
      params.disposition = WindowOpenDisposition::kNewBackgroundTab;
      // At the end: next to an active tab of the group it would go into the
      // group at once, and be saved twice.
      params.tabstrip_index = tab_strip->count();
      params.elvind_container = GetSavedTabContainer(profile, saved_tab);
      Navigate(&params);
      tabs::TabInterface* const tab = tab_strip->GetTabForWebContents(
          params.navigated_or_inserted_contents);
      if (!tab) {
        continue;
      }
      // First the saved tab is this one, then it goes into the group: so the
      // group does not save it as a new one.
      service->UpdateLocalTabId(*group.local_group_id(), guid,
                                tab->GetHandle().raw_value());
      tab_strip->AddToExistingGroup({tab_strip->GetIndexOfTab(tab)},
                                    *group.local_group_id(),
                                    /*add_to_end=*/true);
      const int first =
          tab_strip->GetIndexOfTab(tab_strip->group_model()
                                       ->GetTabGroup(*group.local_group_id())
                                       ->GetFirstTab());
      tab_strip->MoveWebContentsAt(tab_strip->GetIndexOfTab(tab), first + index,
                                   /*select_after_move=*/false);
      ++index;
    }
  }
}

void TurnOn(Profile* profile) {
  ContainerStore* const store = ContainerStore::From(profile);
  if (!store) {
    return;
  }
  store->SetEnabled(true);
  const std::vector<ContainerStore::ClosedTab> closed = store->TakeClosedTabs();
  OpenMissingTabs(profile);
  BrowserWindowInterface* browser = nullptr;
  ProfileBrowserCollection::GetForProfile(profile)->ForEach(
      [&](BrowserWindowInterface* candidate) {
        if (candidate->GetType() == BrowserWindowInterface::Type::TYPE_NORMAL) {
          browser = candidate;
        }
        return !browser;
      },
      BrowserCollection::Order::kActivation);
  if (!browser) {
    return;
  }
  for (const ContainerStore::ClosedTab& tab : closed) {
    if (!store->IsUsable(tab.container_id)) {
      continue;
    }
    NavigateParams params(browser, tab.url, ui::PAGE_TRANSITION_LINK);
    params.disposition = WindowOpenDisposition::kNewBackgroundTab;
    if (tab.pinned) {
      params.tabstrip_add_types |= AddTabTypes::ADD_PINNED;
    }
    params.elvind_container = tab.container_id;
    Navigate(&params);
  }
}

void ReloadTabs(Profile* profile, const std::string& id) {
  ContainerStore* const store = ContainerStore::From(profile);
  if (!store) {
    return;
  }
  for (content::WebContents* contents : store->GetTabs(id)) {
    contents->GetController().Reload(content::ReloadType::BYPASSING_CACHE,
                                     /*check_for_repost=*/false);
  }
}

}  // namespace elvind::containers

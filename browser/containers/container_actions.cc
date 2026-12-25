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
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_tabstrip.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/profile_browser_collection.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/webui_url_constants.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/reload_type.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/referrer.h"
#include "elvind/containers/container_menu_model.h"
#include "elvind/containers/container_store.h"
#include "elvind/containers/containers.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/window_open_disposition.h"
#include "url/gurl.h"

namespace elvind::containers {

namespace {

// Where a page opens again when it changes container.
GURL GetUrlToReopen(content::WebContents* contents) {
  const GURL& url = contents->GetVisibleURL();
  return url.SchemeIsHTTPOrHTTPS() ? url : GURL(chrome::kChromeUINewTabURL);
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
    if (tab && !IsTemporaryId(id)) {
      closed.push_back({id, GetUrlToReopen(contents), tab->IsPinned()});
    }
  }
  CloseTabs(tabs);
  store->SetEnabled(false);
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
  Profile* const profile = browser->GetProfile();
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

  // The same tab with other contents, as when it is put to sleep: it keeps its
  // place, its group and the rest, and the line on it stretches.
  content::WebContents::CreateParams create_params(
      profile, CreateSiteInstance(profile, id, url));
  create_params.initially_hidden =
      old_contents->GetVisibility() == content::Visibility::HIDDEN;
  std::unique_ptr<content::WebContents> new_contents =
      content::WebContents::Create(create_params);
  content::WebContents* const contents = new_contents.get();
  std::unique_ptr<content::WebContents> deleted =
      tab_strip->DiscardWebContents(old_contents, std::move(new_contents));
  deleted.reset();
  contents->GetController().LoadURL(url, content::Referrer(),
                                    ui::PAGE_TRANSITION_LINK, std::string());
  if (tab_strip->GetActiveWebContents() == contents) {
    contents->Focus();
  }
}

std::unique_ptr<ui::SimpleMenuModel> CreateReopenMenu(
    tabs::TabInterface* tab) {
  if (!CanReopen(tab)) {
    return nullptr;
  }
  content::WebContents* const contents = tab->GetContents();
  auto menu = std::make_unique<ContainerMenuModel>(
      contents->GetBrowserContext(),
      ContainerMenuModel::Options{.none = true,
                                  .without = GetContainerId(contents)},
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

void TurnOn(Profile* profile) {
  ContainerStore* const store = ContainerStore::From(profile);
  if (!store) {
    return;
  }
  store->SetEnabled(true);
  const std::vector<ContainerStore::ClosedTab> closed =
      store->TakeClosedTabs();
  BrowserWindowInterface* browser = nullptr;
  ProfileBrowserCollection::GetForProfile(profile)->ForEach(
      [&](BrowserWindowInterface* candidate) {
        if (candidate->GetType() ==
            BrowserWindowInterface::Type::TYPE_NORMAL) {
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

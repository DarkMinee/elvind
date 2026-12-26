// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// What the menus and Settings do with the tabs of the containers (ADR 16).

#ifndef ELVIND_CONTAINERS_CONTAINER_ACTIONS_H_
#define ELVIND_CONTAINERS_CONTAINER_ACTIONS_H_

#include <memory>
#include <string>

class BrowserWindowInterface;
class Profile;

class GURL;

namespace content {
class WebContents;
}

namespace tabs {
class TabInterface;
}

namespace ui {
class SimpleMenuModel;
}

namespace elvind::containers {

// A new empty tab in the container `id`, or in none.
void OpenNewTab(BrowserWindowInterface* browser, const std::string& id);

// Whether the page of `tab` can open in another container: a web page or the
// new tab page.
bool CanReopen(tabs::TabInterface* tab);

// Opens the page of `tab` in the container `id`, or in none, in the place of
// the one that is there. The history of the tab does not go with it.
void Reopen(tabs::TabInterface* tab, const std::string& id);

// Whether a page of `contents` can open in another container by a rule of its
// site: only in a tab of a normal window.
bool CanMove(content::WebContents* contents);

// Opens `url`, that was about to open in `contents`, in the container `id`: in
// the same tab if it was empty or if not `keep_page`, else in a new one beside.
void MoveToContainer(content::WebContents* contents,
                     const GURL& url,
                     const std::string& id,
                     bool keep_page);

// The containers `tab` can be reopened in. Null if there are none.
std::unique_ptr<ui::SimpleMenuModel> CreateReopenMenu(tabs::TabInterface* tab);

// The containers a new tab of `browser` can open in. Null if there are none.
std::unique_ptr<ui::SimpleMenuModel> CreateNewTabMenu(
    BrowserWindowInterface* browser);

// The changes that close tabs. They run a little later, because the tab with
// Settings can be one of them.
void DeleteContainer(Profile* profile, const std::string& id);
void TurnOff(Profile* profile);
// The tabs TurnOff() closed open again.
void TurnOn(Profile* profile);

// Opens the tabs of the open saved groups that could not open before, because
// their container was off or not here yet.
void OpenMissingTabs(Profile* profile);

// Loads again the tabs of the container `id`, whose data is gone.
void ReloadTabs(Profile* profile, const std::string& id);

}  // namespace elvind::containers

#endif  // ELVIND_CONTAINERS_CONTAINER_ACTIONS_H_

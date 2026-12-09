// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The ad blocker's row in the site information panel opened from the
// padlock (ADR 9): the shield, how many items were blocked, and a switch
// that turns blocking on or off for the site.

#ifndef ELVIND_ADBLOCK_UI_PAGE_INFO_ROW_H_
#define ELVIND_ADBLOCK_UI_PAGE_INFO_ROW_H_

#include <memory>

namespace content {
class WebContents;
}

namespace views {
class View;
}

namespace elvind::adblock {

// Null if the page is not a web page or blocking is off in Settings.
std::unique_ptr<views::View> CreatePageInfoRow(
    content::WebContents* web_contents);

}  // namespace elvind::adblock

#endif  // ELVIND_ADBLOCK_UI_PAGE_INFO_ROW_H_

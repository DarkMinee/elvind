// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef ELVIND_TABS_BESIDE_COLUMN_H_
#define ELVIND_TABS_BESIDE_COLUMN_H_

#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size.h"

namespace views {
class BubbleDialogDelegate;
class View;
}  // namespace views

namespace elvind::tabs {

// Where a bubble goes that opens beside the column of vertical tabs: always at
// the same distance from its edge, toward the page. The preview of a tab, the
// label of a group and the menu of a group all use it. `size` is the size of
// the bubble with its shadow, `y` the top of what it is about, in the screen.
gfx::Rect BoundsBesideColumn(views::BubbleDialogDelegate& bubble,
                             const views::View& column,
                             const gfx::Size& size,
                             int y);

}  // namespace elvind::tabs

#endif  // ELVIND_TABS_BESIDE_COLUMN_H_

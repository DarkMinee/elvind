// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// "Goccia" (ADR 10, "Tear a tab into a window"): a tab pulled down stretches
// into a drop that hangs from where it was grabbed, by a neck that thins; past
// a threshold the neck snaps and the drop opens into the new window.

#ifndef ELVIND_TABS_TAB_HANG_H_
#define ELVIND_TABS_TAB_HANG_H_

#include "elvind/tabs/tab_motion.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect_f.h"

namespace views {
class View;
class Widget;
}  // namespace views

namespace elvind::tabs {

// The dragged `tab`, whose visible shape is `body` (in the view), was grabbed
// at `grab` (a share of its width) and is pulled `pull` DIP down; the neck
// snaps at `reach`. Call at every move; it goes back when `pull` is small.
// In a column the pull is towards the page. `slack` is how much of it is still
// a move along the strip.
void Hang(views::View* tab,
          const gfx::RectF& body,
          float radius,
          SkColor color,
          float grab,
          float pull,
          float reach,
          Place place = Place::kStrip,
          float slack = 6);

// The drag ended before the neck snapped: the drop goes back, smoothly.
void HangRelease();

// The neck snaps: what is left in the strip is drawn back, the drop waits for
// its window.
void HangSnap();

// The window of the torn tab grows out of the drop, around the pointer
// (`pointer`, in the window; the tab was grabbed at `grab_x`, `grab_y` DIP
// from its corner and is `tab` large). Call right before it is shown.
void OpenFromDrop(views::Widget* widget,
                  const gfx::Point& pointer,
                  const gfx::Point& grab,
                  const gfx::Size& tab);

}  // namespace elvind::tabs

#endif  // ELVIND_TABS_TAB_HANG_H_

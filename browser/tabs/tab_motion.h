// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// How a tab arrives and leaves (ADR 10, "Open a tab: A fuoco" and "Close a
// tab"): a new tab is a blurred cloud that comes into focus; a closing tab is
// eroded from left to right and blown to the right while its slot closes.
// Each effect gives the view a layer while it runs and removes it at the end.

#ifndef ELVIND_TABS_TAB_MOTION_H_
#define ELVIND_TABS_TAB_MOTION_H_

#include "third_party/skia/include/core/SkColor.h"

namespace views {
class View;
}  // namespace views

namespace elvind::tabs {

// The tab `view` comes into focus: blur 10 px to 0, scale 0.94 to 1, opacity
// 0 to 1, in 360 ms after 40 ms. Nothing with reduced motion.
void FocusIn(views::View* view);

// Whether `view` was opened (FocusIn) in the last second: its page then
// grows as a circle from under it ("A fuoco").
bool WasJustOpened(const views::View* view);

// The tab `view` dissolves into fine dust of its own colours (`background`,
// `foreground`): eroded from left to right, the grains blown to the right,
// in 240 ms while its slot closes; the last grains fade by 720 ms. Nothing
// with reduced motion.
void Dissolve(views::View* view, SkColor background, SkColor foreground);

// "Trascina" (ADR 10): a dragged tab lifts 4 px (3% larger) over a shadow
// (`lifted`), and settles back when it is dropped. No tilt, no bounce.
void Lift(views::View* view, bool lifted);

}  // namespace elvind::tabs

#endif  // ELVIND_TABS_TAB_MOTION_H_

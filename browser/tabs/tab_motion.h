// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// How a tab arrives and leaves (ADR 10, "Open a tab: A fuoco" and "Close a
// tab"): a new tab is a blurred cloud that comes into focus; a closing tab is
// eroded from left to right and blown to the right while its slot closes.
// Each effect gives the view a layer while it runs and removes it at the end.

#ifndef ELVIND_TABS_TAB_MOTION_H_
#define ELVIND_TABS_TAB_MOTION_H_

#include "base/functional/callback.h"
#include "base/time/time.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/gfx/geometry/rect_f.h"

namespace views {
class View;
}  // namespace views

namespace elvind::tabs {

// The tab `view` comes into focus: blur 10 px to 0, scale 0.94 to 1, opacity
// 0 to 1, in 360 ms after 40 ms (and after `delay`). Nothing with reduced
// motion.
void FocusIn(views::View* view, base::TimeDelta delay = base::TimeDelta());

// "Si stacca un pezzo" (ADR 10, "Duplicate a tab"). The command says which
// tab it is about to copy; the tab strip asks, when the copy is inserted.
enum class Duplicated { kNone, kActiveTab, kOtherTab };
void SetDuplicating(Duplicated what);
Duplicated TakeDuplicating();

// A piece swells out of the right side of `source`, whose visible shape is
// `body` (in the view), then slides into the slot of `copy`, its neck
// snapping, and blurs into the cloud the copy comes into focus from.
// `color` gives the colour of the active tab. `swollen` runs once the piece
// has swollen out (170 ms): the slot opens and the copy comes into focus then.
// It does not run if either tab goes away first. Returns false, without
// keeping `swollen`, if there is nothing to animate.
bool SplitOff(views::View* source,
              views::View* copy,
              const gfx::RectF& body,
              float radius,
              Duplicated what,
              base::RepeatingCallback<SkColor()> color,
              base::OnceClosure swollen);

// The X of a tab, and the icon it takes the place of in a narrow tab, fade in
// and out, in the horizontal strip and in the column.
inline constexpr base::TimeDelta kPartFadeIn = base::Milliseconds(180);
inline constexpr base::TimeDelta kPartFadeOut = base::Milliseconds(130);

// Whether `view` was opened (FocusIn) in the last second: its page then
// grows as a circle from under it ("A fuoco").
bool WasJustOpened(const views::View* view);

// `view` (a closed tab, a deleted bookmark) turns to dust: wiped from left to
// right while its slot closes, each grain with the colour of the pixel it
// comes from, blown to the right. `view` may go away at once. Nothing with
// reduced motion.
void Dissolve(views::View* view);

// "Trascina" (ADR 10): a dragged tab lifts 4 px (3% larger) over a shadow
// (`lifted`), and settles back when it is dropped. No tilt, no bounce.
void Lift(views::View* view, bool lifted);

// A lifted tab and its shadow are not drawn while something else is drawn in
// their place (tab_hang.h).
void HideLifted(views::View* view, bool hidden);

// "Pulita col numero che cresce" (ADR 10): the tabs of a group that collapses
// fold one at a time, this long after each other. A large group does not take
// longer than one of seven tabs.
inline constexpr base::TimeDelta GroupFoldStep(int tabs) {
  return tabs <= 7 ? base::Milliseconds(130) : base::Milliseconds(780) / (tabs - 1);
}
// When it opens they unfold closer together.
inline constexpr base::TimeDelta GroupUnfoldStep(int tabs) {
  return tabs <= 8 ? base::Milliseconds(75)
                   : base::Milliseconds(525) / (tabs - 1);
}
// The first tab is folded, and counted, this long after the start.
inline constexpr base::TimeDelta kGroupFoldFirst = base::Milliseconds(204);

}  // namespace elvind::tabs

#endif  // ELVIND_TABS_TAB_MOTION_H_

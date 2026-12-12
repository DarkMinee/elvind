// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// "Si srotola" for a whole small window (ADR 10): the permission box
// unrolls from the top like the main menu, its rows arriving one after
// another.

#ifndef ELVIND_MOTION_WIDGET_MOTION_H_
#define ELVIND_MOTION_WIDGET_MOTION_H_

#include <memory>

#include "base/functional/callback.h"
#include "ui/compositor/layer_tree_owner.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect.h"

namespace ui {
class Layer;
}  // namespace ui

namespace views {
class View;
class Widget;
}  // namespace views

namespace elvind::motion {

// Call right before the widget is shown. `rows`, if given, has its visible
// children arrive one after another (35 ms apart, at most 8).
void Unroll(views::Widget* widget, views::View* rows = nullptr);

// "Nebbia" (ADR 10): a dark violet mist rises from the bottom and fills a
// new incognito window, then clears to show it. Call right before the
// window is shown.
void Mist(views::Widget* widget);

// The same mist rises over an incognito window that is about to close, then
// `done` runs (hide the window then: the mist goes away with it). Returns
// false, without running `done`, when there is nothing to animate.
bool MistOut(views::Widget* widget, base::OnceClosure done);

// "Goccia che segue il mouse" (ADR 10, tab preview): a drop comes out of the
// bottom of the tab (`tab`, in screen coordinates), hangs from it by a neck
// and widens into `card`, whose neck disappears (450 ms); the window of
// `card` fades in over it at the end. Call right before that window is
// shown. Called again while the drop goes back, it comes out from there.
void DropOut(views::View* card,
             const gfx::Rect& tab,
             SkColor color,
             float radius);

// The other way: the drop is drawn back into the tab (320 ms). Call right
// before the window of `card` is closed.
void DropBack(views::View* card,
              const gfx::Rect& tab,
              SkColor color,
              float radius);

// The suggestions dropdown (or another popup over a window) folds up toward
// its top edge in 220 ms as it closes. Call right before the widget is
// hidden: a copy of what it shows folds up over its parent window.
void FoldUp(views::Widget* widget);

// A bubble grows out of `screen_point` (the button it belongs to) as it
// appears (280 ms). Call right before the widget is shown.
void GrowFrom(views::Widget* widget, const gfx::Point& screen_point);

// A bubble shrinks back into `screen_point` as it closes (240 ms). Call right
// before the widget is closed: a copy of it shrinks over its parent window.
void ShrinkInto(views::Widget* widget, const gfx::Point& screen_point);

// The page of a newly opened tab grows as a circle from `center` (in the
// layer's coordinates, under the tab) to the whole layer, in 420 ms.
// `below`, if given, is a copy of the page that was shown before: it stays
// under the circle until the circle covers it. The circle waits (at most
// 2.5 s) until `ready` says the new page has painted, so it never grows
// over an empty page.
void CircleReveal(::ui::Layer* layer,
                  const gfx::Point& center,
                  std::unique_ptr<::ui::LayerTreeOwner> below = nullptr,
                  base::RepeatingCallback<bool()> ready = {});

}  // namespace elvind::motion

#endif  // ELVIND_MOTION_WIDGET_MOTION_H_

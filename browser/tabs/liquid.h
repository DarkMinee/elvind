// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// "Liquido" (ADR 10, "Active tab"): the fill of the active tab is a drop. When
// another tab becomes active it stretches towards it, leaves a part behind on a
// thread that thins and breaks, and gathers there. Only the fill: the page, the
// titles and the icons change at once.

#ifndef ELVIND_TABS_LIQUID_H_
#define ELVIND_TABS_LIQUID_H_

#include "base/functional/callback.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/gfx/geometry/rect_f.h"

namespace gfx {
class Canvas;
}  // namespace gfx

namespace views {
class View;
}  // namespace views

namespace elvind::tabs {

struct LiquidLook {
  // The visible shape of a tab, in the tab.
  base::RepeatingCallback<gfx::RectF(const views::View*)> fill;
  // The colour of the active tab, now.
  base::RepeatingCallback<SkColor()> color;
  float radius = 0;
};

// The drop goes from `from` to `to`, both in `host`, that paints it behind the
// tabs with PaintLiquid(); `on_layer` if the tabs have layers above the one of
// `host`: then it has a layer of its own, just below that. If it was already
// moving it goes on from the shape it has. Nothing, and the drop that was there
// goes away, if one of the tabs cannot be seen, or with reduced motion.
void PourLiquid(views::View* host,
                views::View* from,
                views::View* to,
                LiquidLook look,
                bool on_layer);

// The active tab has its own fill at once: something else moves it now.
void StopLiquid(views::View* host);
void StopLiquidTo(const views::View* tab);

// Whether the drop is still on its way to `tab`, that has no fill until then.
bool IsLiquidComing(const views::View* tab);

void PaintLiquid(const views::View* host, gfx::Canvas* canvas);

}  // namespace elvind::tabs

#endif  // ELVIND_TABS_LIQUID_H_

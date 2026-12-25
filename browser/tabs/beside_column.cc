// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/tabs/beside_column.h"

#include <algorithm>

#include "ui/display/display.h"
#include "ui/display/screen.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/outsets.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/bubble/bubble_frame_view.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"

namespace elvind::tabs {

gfx::Rect BoundsBesideColumn(views::BubbleDialogDelegate& bubble,
                             const views::View& column,
                             const gfx::Size& size,
                             int y) {
  constexpr int kGap = 6;
  // The shadow is part of the bounds, but not of the card.
  const gfx::Insets shadow =
      bubble.GetBubbleFrameView()->bubble_border()->GetInsets();
  gfx::Rect card(size);
  card.Inset(shadow);

  const gfx::Rect edge = column.GetBoundsInScreen();
  gfx::Rect area = display::Screen::Get()->GetDisplayMatching(edge).work_area();
  bool on_right = false;
  if (const views::Widget* const parent = bubble.GetWidget()->parent()) {
    const gfx::Rect window = parent->GetWindowBoundsInScreen();
    on_right = edge.CenterPoint().x() > window.CenterPoint().x();
    // Inside the window too, if it is tall enough.
    const gfx::Rect inside = gfx::IntersectRects(area, window);
    if (inside.height() >= card.height()) {
      area = inside;
    }
  }
  card.set_origin(
      {on_right ? edge.x() - kGap - card.width() : edge.right() + kGap,
       std::clamp(y, area.y(),
                  std::max(area.y(), area.bottom() - card.height()))});
  card.Outset(gfx::Outsets::TLBR(shadow.top(), shadow.left(), shadow.bottom(),
                                 shadow.right()));
  return card;
}

}  // namespace elvind::tabs

// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/containers/container_line.h"

#include <algorithm>

#include "cc/paint/paint_flags.h"
#include "elvind/motion/motion.h"
#include "elvind/motion/motion_tokens.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"

namespace elvind::containers {

namespace {

constexpr float kThicknessOnTop = 2.5f;
constexpr float kThicknessInColumn = 3;
// From the ends of the edge it is on.
constexpr float kMargin = 7;
constexpr float kRadius = 2;

}  // namespace

ContainerLine::ContainerLine(views::View* tab) : tab_(tab) {
  stretch_.SetSlideDuration(motion::kExtraLong);
  stretch_.SetTweenType(motion::kSoftTween);
  stretch_.Reset(1);
}

ContainerLine::~ContainerLine() = default;

void ContainerLine::SetContainer(const std::string& id, SkColor color) {
  if (id_ == id && color_ == color) {
    return;
  }
  const bool moved = id_ && id_ != id;
  id_ = id;
  color_ = color;
  if (moved && !id.empty() && motion::ShouldAnimate() && tab_->GetWidget() &&
      tab_->GetWidget()->IsVisible()) {
    stretch_.Reset(0);
    stretch_.Show();
  } else if (moved) {
    stretch_.Reset(1);
  }
  tab_->SchedulePaint();
}

void ContainerLine::Paint(gfx::Canvas* canvas,
                          const gfx::RectF& shape,
                          bool in_column) const {
  if (!id_ || id_->empty()) {
    return;
  }
  // From the middle.
  const float length =
      std::max(0.0f, (in_column ? shape.height() : shape.width()) -
                         2 * kMargin) *
      static_cast<float>(stretch_.GetCurrentValue());
  if (length <= 0) {
    return;
  }
  const gfx::RectF line =
      in_column ? gfx::RectF(shape.right() - kThicknessInColumn,
                             shape.CenterPoint().y() - length / 2,
                             kThicknessInColumn, length)
                : gfx::RectF(shape.CenterPoint().x() - length / 2, shape.y(),
                             length, kThicknessOnTop);
  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setColor(color_);
  canvas->DrawRoundRect(line, std::min(kRadius, length / 2), flags);
}

void ContainerLine::AnimationProgressed(const gfx::Animation* animation) {
  tab_->SchedulePaint();
}

void ContainerLine::AnimationEnded(const gfx::Animation* animation) {
  tab_->SchedulePaint();
}

}  // namespace elvind::containers

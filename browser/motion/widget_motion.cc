// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/motion/widget_motion.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"
#include "elvind/motion/motion.h"
#include "elvind/motion/motion_tokens.h"
#include "ui/compositor/layer.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/views/animation/animation_builder.h"
#include "ui/views/view.h"
#include "ui/views/view_tracker.h"
#include "ui/views/widget/widget.h"

namespace elvind::motion {

void Unroll(views::Widget* widget, views::View* rows) {
  if (!widget || !widget->GetLayer() || !ShouldAnimate()) {
    return;
  }
  ::ui::Layer* layer = widget->GetLayer();
  const gfx::Rect full(layer->bounds().size());
  layer->SetClipRect(gfx::Rect(full.width(), 0));
  layer->SetOpacity(0.6f);
  views::AnimationBuilder()
      .OnEnded(base::BindOnce(
          [](base::WeakPtr<views::Widget> widget) {
            if (widget && widget->GetLayer()) {
              widget->GetLayer()->SetClipRect(gfx::Rect());
            }
          },
          widget->GetWeakPtr()))
      .Once()
      .SetDuration(kMedium)
      .SetClipRect(layer, full, kSoftTween)
      .SetOpacity(layer, 1.0f, kSoftTween);

  if (!rows) {
    return;
  }
  constexpr int kMaxStaggered = 8;
  int index = 0;
  for (views::View* child : rows->children()) {
    if (!child->GetVisible() || child->layer()) {
      continue;
    }
    child->SetPaintToLayer();
    child->layer()->SetFillsBoundsOpaquely(false);
    child->layer()->SetOpacity(0);
    gfx::Transform from;
    from.Translate(0, -6);
    child->layer()->SetTransform(from);
    // The row's own layer goes once it has arrived (later, not while the
    // animation is ending).
    auto destroy_layer = [](std::unique_ptr<views::ViewTracker> tracker) {
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE, base::BindOnce(
                         [](std::unique_ptr<views::ViewTracker> tracker) {
                           if (tracker->view()) {
                             tracker->view()->DestroyLayer();
                           }
                         },
                         std::move(tracker)));
    };
    views::AnimationBuilder()
        .OnEnded(base::BindOnce(
            destroy_layer, std::make_unique<views::ViewTracker>(child)))
        .OnAborted(base::BindOnce(
            destroy_layer, std::make_unique<views::ViewTracker>(child)))
        .Once()
        .Offset(kStagger * std::min(index, kMaxStaggered))
        .SetDuration(base::Milliseconds(220))
        .SetOpacity(child->layer(), 1.0f, kSoftTween)
        .SetTransform(child->layer(), gfx::Transform(), kSoftTween);
    ++index;
  }
}

}  // namespace elvind::motion

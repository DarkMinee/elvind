// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The line on a tab that says which container it is in, in the colour of the
// container (ADR 16): on the upper edge of a tab on top, on the right edge of
// a tab in the column. Part of the painting of the tab, so it goes with it.

#ifndef ELVIND_CONTAINERS_CONTAINER_LINE_H_
#define ELVIND_CONTAINERS_CONTAINER_LINE_H_

#include <optional>
#include <string>

#include "base/memory/raw_ptr.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/slide_animation.h"

namespace gfx {
class Canvas;
class RectF;
}  // namespace gfx

namespace views {
class View;
}

namespace elvind::containers {

class ContainerLine : public gfx::AnimationDelegate {
 public:
  explicit ContainerLine(views::View* tab);
  ContainerLine(const ContainerLine&) = delete;
  ContainerLine& operator=(const ContainerLine&) = delete;
  ~ContainerLine() override;

  // An empty `id` for no container. The line stretches when the tab changes
  // container, not when it arrives.
  void SetContainer(const std::string& id, SkColor color);

  // `shape` is the visible part of the tab.
  void Paint(gfx::Canvas* canvas, const gfx::RectF& shape, bool in_column) const;

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override;
  void AnimationEnded(const gfx::Animation* animation) override;

 private:
  const raw_ptr<views::View> tab_;
  std::optional<std::string> id_;
  SkColor color_ = SK_ColorTRANSPARENT;
  gfx::SlideAnimation stretch_{this};
};

}  // namespace elvind::containers

#endif  // ELVIND_CONTAINERS_CONTAINER_LINE_H_

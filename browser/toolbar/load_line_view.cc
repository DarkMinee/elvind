// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/toolbar/load_line_view.h"

#include <algorithm>

#include "cc/paint/paint_flags.h"
#include "cc/paint/paint_shader.h"
#include "content/public/browser/web_contents.h"
#include "elvind/motion/motion.h"
#include "elvind/motion/motion_tokens.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkPoint.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/scoped_canvas.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkRRect.h"

namespace elvind::toolbar {

LoadLineView::LoadLineView() {
  SetCanProcessEventsWithinSubtree(false);
  SetVisible(false);
}

LoadLineView::~LoadLineView() = default;

void LoadLineView::Watch(content::WebContents* contents) {
  if (contents == web_contents()) {
    return;
  }
  Observe(contents);
  move_.Stop();
  fade_.Stop();
  stopping_ = false;
  if (contents && contents->ShouldShowLoadingUI()) {
    shown_ = target_ = std::max(0.05, contents->GetLoadProgress());
    opacity_ = 1;
    SetVisible(true);
  } else {
    SetVisible(false);
  }
  SchedulePaint();
}

void LoadLineView::DidStartLoading() {
  if (!web_contents()->ShouldShowLoadingUI()) {
    return;
  }
  fade_.Stop();
  move_.Stop();
  opacity_ = 1;
  shown_ = target_ = 0;
  stopping_ = false;
  SetVisible(true);
  GoTo(0.08);
}

void LoadLineView::LoadProgressChanged(double progress) {
  if (GetVisible() && !fade_.is_animating()) {
    GoTo(progress);
  }
}

void LoadLineView::DidStopLoading() {
  if (GetVisible() && !fade_.is_animating()) {
    stopping_ = true;
    GoTo(1);
  }
}

void LoadLineView::WebContentsDestroyed() {
  move_.Stop();
  fade_.Stop();
  SetVisible(false);
}

void LoadLineView::AnimationProgressed(const gfx::Animation* animation) {
  if (animation == &move_) {
    shown_ = from_ + (target_ - from_) *
                         gfx::Tween::CalculateValue(motion::kSoftTween,
                                                    move_.GetCurrentValue());
  } else {
    opacity_ = 1 - fade_.GetCurrentValue();
  }
  SchedulePaint();
}

void LoadLineView::AnimationEnded(const gfx::Animation* animation) {
  AnimationProgressed(animation);
  if (animation == &move_ && stopping_ && target_ >= 1) {
    stopping_ = false;
    fade_.SetDuration(motion::ShouldAnimate() ? motion::kMedium
                                              : motion::kReducedFade);
    fade_.Start();
  } else if (animation == &fade_) {
    SetVisible(false);
  }
}

void LoadLineView::OnPaint(gfx::Canvas* canvas) {
  if (width() <= 0 || shown_ <= 0) {
    return;
  }
  const float w = static_cast<float>(width());
  const SkPoint points[] = {SkPoint::Make(0, 0), SkPoint::Make(w, 0)};
  const SkColor4f colors[] = {SkColor4f::FromColor(motion::kElioViolet),
                              SkColor4f::FromColor(motion::kElioPeach)};
  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setShader(cc::PaintShader::MakeLinearGradient(points, colors, nullptr,
                                                      2, SkTileMode::kClamp));
  flags.setAlphaf(static_cast<float>(opacity_));
  // The line runs along the whole bottom edge of the bar, following its
  // rounded ends: the bottom half of the bar's outline, filled from the left
  // up to the progress.
  const float h = static_cast<float>(height());
  const float radius = std::min(static_cast<float>(corner_radius_), h / 2);
  SkPath outer = SkPath::RRect(SkRRect::MakeRectXY(
      SkRect::MakeWH(w, h), radius, radius));
  SkPath inner = SkPath::RRect(SkRRect::MakeRectXY(
      SkRect::MakeLTRB(kThickness, kThickness, w - kThickness, h - kThickness),
      std::max(0.0f, radius - kThickness),
      std::max(0.0f, radius - kThickness)));
  gfx::ScopedCanvas scoped(canvas);
  canvas->ClipPath(outer, /*do_anti_alias=*/true);
  canvas->sk_canvas()->clipPath(inner, SkClipOp::kDifference,
                                /*do_anti_alias=*/true);
  canvas->DrawRect(gfx::RectF(0, h / 2, w * static_cast<float>(shown_), h / 2),
                   flags);
}

void LoadLineView::GoTo(double target) {
  target = std::clamp(target, 0.0, 1.0);
  if (target < target_) {
    // The line never goes back during one load.
    return;
  }
  from_ = shown_;
  target_ = target;
  if (!motion::ShouldAnimate()) {
    move_.Stop();
    shown_ = target_;
    SchedulePaint();
    if (stopping_ && target_ >= 1) {
      AnimationEnded(&move_);
    }
    return;
  }
  move_.SetDuration(motion::kShort);
  move_.Start();
}

BEGIN_METADATA(LoadLineView)
END_METADATA

}  // namespace elvind::toolbar

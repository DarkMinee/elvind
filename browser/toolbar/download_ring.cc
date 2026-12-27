// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/toolbar/download_ring.h"

#include <algorithm>
#include <utility>

#include "cc/paint/paint_flags.h"
#include "cc/paint/paint_shader.h"
#include "elvind/motion/cpu_paint.h"
#include "elvind/motion/motion.h"
#include "elvind/motion/motion_tokens.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkPathBuilder.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/skia_conversions.h"

namespace elvind::toolbar {

namespace {

// The ring is open 70 degrees at the bottom (Skia: 0 is right, 90 down).
constexpr float kStart = 90 + 35;
constexpr float kSweep = 360 - 70;

// The sheen runs for 900 ms, then pauses for 700 ms.
constexpr base::TimeDelta kSheenRun = base::Milliseconds(900);
constexpr base::TimeDelta kSheenPeriod = base::Milliseconds(1600);

void Arc(gfx::Canvas* canvas,
         const SkRect& oval,
         float start,
         float sweep,
         const cc::PaintFlags& flags) {
  if (sweep <= 0.1f) {
    return;
  }
  canvas->DrawPath(SkPathBuilder().arcTo(oval, start, sweep, true).detach(),
                   flags);
}

}  // namespace

DownloadRing::DownloadRing(base::RepeatingClosure repaint)
    : repaint_(std::move(repaint)) {
  sheen_animation_.SetDuration(kSheenPeriod);
}

DownloadRing::~DownloadRing() = default;

void DownloadRing::SetProgress(int percentage) {
  const double target = std::clamp(percentage, 0, 100) / 100.0;
  const double now = Fill();
  if (!active_) {
    active_ = true;
    fill_from_ = fill_to_ = 0;
  }
  // Never back: a new file lowers the average, the ring waits for it.
  if (target <= fill_to_) {
    if (!sheen_animation_.is_animating() && motion::ShouldAnimate()) {
      sheen_animation_.Start();
    }
    return;
  }
  fill_from_ = now;
  fill_to_ = target;
  if (motion::ShouldAnimate()) {
    fill_animation_.SetDuration(motion::kMedium);
    fill_animation_.Start();
    if (!sheen_animation_.is_animating()) {
      sheen_animation_.Start();
    }
  } else {
    fill_from_ = fill_to_;
  }
  repaint_.Run();
}

void DownloadRing::Reset() {
  active_ = false;
  fill_from_ = fill_to_ = 0;
  fill_animation_.Stop();
  sheen_animation_.Stop();
  repaint_.Run();
}

void DownloadRing::Rest() {
  resting_ = true;
  sheen_animation_.Stop();
  resting_ = false;
}

double DownloadRing::Fill() const {
  if (!fill_animation_.is_animating()) {
    return fill_to_;
  }
  return fill_from_ + (fill_to_ - fill_from_) *
                          gfx::Tween::CalculateValue(
                              motion::kSoftTween,
                              fill_animation_.GetCurrentValue());
}

void DownloadRing::Paint(gfx::Canvas* canvas,
                         const gfx::RectF& bounds,
                         float stroke,
                         SkColor track) const {
  // On the CPU, for the gradient of so small a ring.
  gfx::RectF area = bounds;
  area.Outset(stroke / 2 + 1);
  motion::PaintOnCpu(canvas, gfx::ToEnclosingRect(area),
                     [&](gfx::Canvas* memory) {
                       PaintRing(memory, bounds, stroke, track);
                     });
}

void DownloadRing::PaintRing(gfx::Canvas* canvas,
                             const gfx::RectF& bounds,
                             float stroke,
                             SkColor track) const {
  const SkRect oval = gfx::RectFToSkRect(bounds);
  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setStyle(cc::PaintFlags::kStroke_Style);
  flags.setStrokeCap(cc::PaintFlags::kRound_Cap);
  flags.setStrokeWidth(stroke);

  flags.setColor(track);
  Arc(canvas, oval, kStart, kSweep, flags);

  const float fill = static_cast<float>(kSweep * Fill());
  const SkColor4f colors[] = {
      SkColor4f::FromColor(motion::kElioViolet),
      SkColor4f::FromColor(motion::kElioPeach)};
  flags.setShader(cc::PaintShader::MakeSweepGradient(
      oval.centerX(), oval.centerY(), colors, nullptr, 2, SkTileMode::kClamp,
      kStart, kStart + kSweep));
  Arc(canvas, oval, kStart, fill, flags);

  // The sheen, from the start of the ring to the fill point.
  if (sheen_animation_.is_animating() && fill > 20) {
    const double t = sheen_animation_.GetCurrentValue() *
                     kSheenPeriod.InMillisecondsF() /
                     kSheenRun.InMillisecondsF();
    if (t < 1) {
      constexpr float kLength = 26;
      const float head = static_cast<float>(
          gfx::Tween::CalculateValue(gfx::Tween::EASE_IN_OUT, t) *
          (fill + kLength));
      const float from = std::max(0.0f, head - kLength);
      const float to = std::min(fill, head);
      cc::PaintFlags sheen;
      sheen.setAntiAlias(true);
      sheen.setStyle(cc::PaintFlags::kStroke_Style);
      sheen.setStrokeCap(cc::PaintFlags::kRound_Cap);
      sheen.setStrokeWidth(stroke);
      sheen.setColor(SkColorSetA(SK_ColorWHITE, 110));
      Arc(canvas, oval, kStart + from, to - from, sheen);
    }
  }
}

void DownloadRing::AnimationProgressed(const gfx::Animation* animation) {
  repaint_.Run();
}

void DownloadRing::AnimationEnded(const gfx::Animation* animation) {
  if (animation == &sheen_animation_ && active_ && !resting_ &&
      motion::ShouldAnimate()) {
    sheen_animation_.Start();
  }
  repaint_.Run();
}

}  // namespace elvind::toolbar

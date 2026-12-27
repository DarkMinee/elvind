// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/tabs/throbber.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "cc/paint/paint_filter.h"
#include "cc/paint/paint_flags.h"
#include "cc/paint/paint_shader.h"
#include "elvind/motion/cpu_paint.h"
#include "elvind/motion/motion.h"
#include "elvind/motion/motion_tokens.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkPathBuilder.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/image/image_skia.h"

namespace elvind::tabs {

namespace {

constexpr float kWaitingStroke = 2.0f;
constexpr float kLoadingStroke = 1.4f;

SkRect Oval(const gfx::Rect& bounds, float stroke, float scale = 1) {
  gfx::RectF oval(bounds);
  oval.Inset(stroke / 2 + 0.5f);
  const gfx::PointF c = oval.CenterPoint();
  const float r = oval.width() / 2 * scale;
  return SkRect::MakeLTRB(c.x() - r, c.y() - r, c.x() + r, c.y() + r);
}

void Arc(gfx::Canvas* canvas,
         const SkRect& oval,
         float start,
         float sweep,
         float stroke,
         float alpha,
         bool gradient) {
  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setStyle(cc::PaintFlags::kStroke_Style);
  flags.setStrokeCap(cc::PaintFlags::kRound_Cap);
  flags.setStrokeWidth(stroke);
  if (gradient) {
    const SkColor4f colors[] = {SkColor4f::FromColor(motion::kElioViolet),
                                SkColor4f::FromColor(motion::kElioPeach)};
    // Violet at the tail, peach at the head, along the arc.
    flags.setShader(cc::PaintShader::MakeSweepGradient(
        oval.centerX(), oval.centerY(), colors, nullptr, 2,
        SkTileMode::kClamp, start, start + std::max(sweep, 1.0f)));
    flags.setAlphaf(alpha);
  } else {
    flags.setColor(SkColorSetA(motion::kElioViolet,
                               static_cast<U8CPU>(255 * alpha)));
  }
  // On the CPU: the icon is small, and it turns while the first page loads.
  gfx::RectF area = gfx::SkRectToRectF(oval);
  area.Outset(stroke / 2 + 1);
  motion::PaintOnCpu(
      canvas, gfx::ToEnclosingRect(area), [&](gfx::Canvas* memory) {
        if (sweep >= 359.9f) {
          memory->sk_canvas()->drawOval(oval, flags);
          return;
        }
        memory->DrawPath(SkPathBuilder().arcTo(oval, start, sweep, true).detach(),
                         flags);
      });
}

}  // namespace

void PaintThrobberWaiting(gfx::Canvas* canvas,
                          const gfx::Rect& bounds,
                          base::TimeDelta elapsed,
                          ArcState* state) {
  const double turns = elapsed.InSecondsF() / 1.5;
  state->start =
      static_cast<float>(-90 - 360 * (turns - std::floor(turns)));
  state->sweep = 80;
  Arc(canvas, Oval(bounds, kWaitingStroke), state->start, state->sweep,
      kWaitingStroke, 0.45f, /*gradient=*/false);
}

void PaintThrobberLoading(gfx::Canvas* canvas,
                          const gfx::Rect& bounds,
                          base::TimeDelta elapsed,
                          ArcState* state) {
  const double s = elapsed.InSecondsF();
  const double turns = s / 1.55;
  // Breathing: length 5 to 28 of 38 (the circumference), smoothly.
  const double breath = 0.5 - 0.5 * std::cos(2 * std::numbers::pi * s / 1.85);
  const double length = 5 + 23 * breath;
  state->sweep = static_cast<float>(360 * length / 38);
  // The head turns steadily; the tail follows the breath.
  const double head = -90 + 360 * (turns - std::floor(turns));
  state->start = static_cast<float>(head - state->sweep);
  Arc(canvas, Oval(bounds, kLoadingStroke), state->start, state->sweep,
      kLoadingStroke, 1, /*gradient=*/true);
}

void PaintThrobberDone(gfx::Canvas* canvas,
                       const gfx::Rect& bounds,
                       base::TimeDelta elapsed,
                       const ArcState& state) {
  const double ms = elapsed.InMillisecondsF();
  if (ms < 300) {
    // The arc closes into a ring where it is.
    const double t = gfx::Tween::CalculateValue(motion::kSoftTween, ms / 300);
    const float sweep =
        static_cast<float>(state.sweep + (360 - state.sweep) * t);
    Arc(canvas, Oval(bounds, kLoadingStroke), state.start, sweep,
        kLoadingStroke, 1, /*gradient=*/true);
    return;
  }
  // The ring widens x1.6 and fades.
  const double t = std::min(1.0, (ms - 300) / 380);
  const double e = gfx::Tween::CalculateValue(motion::kSoftTween, t);
  Arc(canvas, Oval(bounds, kLoadingStroke, static_cast<float>(1 + 0.6 * e)),
      state.start, 360, kLoadingStroke, static_cast<float>(1 - t),
      /*gradient=*/true);
}

bool PaintFaviconDone(gfx::Canvas* canvas,
                      const gfx::ImageSkia& icon,
                      const gfx::Rect& bounds,
                      base::TimeDelta elapsed) {
  const double ms = elapsed.InMillisecondsF();
  if (ms < 300) {
    return false;
  }
  const double t = std::min(1.0, (ms - 300) / 360);
  const double e = gfx::Tween::CalculateValue(motion::kSoftTween, t);
  const float scale = static_cast<float>(0.7 + 0.3 * e);
  const float blur = static_cast<float>(4 * (1 - e));
  // On the CPU, like the ring, for the blur. It spreads outside the icon.
  gfx::Rect area = bounds;
  area.Outset(8);
  motion::PaintOnCpu(canvas, area, [&](gfx::Canvas* memory) {
    const gfx::PointF c = gfx::RectF(bounds).CenterPoint();
    memory->Translate(gfx::Vector2d(static_cast<int>(c.x()),
                                    static_cast<int>(c.y())));
    memory->sk_canvas()->scale(scale, scale);
    memory->Translate(gfx::Vector2d(-static_cast<int>(c.x()),
                                    -static_cast<int>(c.y())));
    cc::PaintFlags flags;
    flags.setAlphaf(static_cast<float>(std::min(1.0, 0.3 + e)));
    if (blur > 0.05f) {
      flags.setImageFilter(sk_make_sp<cc::BlurPaintFilter>(
          blur / 2, blur / 2, SkTileMode::kDecal, nullptr));
    }
    memory->DrawImageInt(icon, 0, 0, icon.width(), icon.height(), bounds.x(),
                         bounds.y(), bounds.width(), bounds.height(),
                         /*filter=*/true, flags);
  });
  return true;
}

}  // namespace elvind::tabs

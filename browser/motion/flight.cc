// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/motion/flight.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <utility>

#include "base/functional/callback_helpers.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/rand_util.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "cc/paint/paint_flags.h"
#include "cc/paint/paint_shader.h"
#include "elvind/motion/motion.h"
#include "elvind/motion/motion_tokens.h"
#include "elvind/motion/per_frame.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkPathBuilder.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/layer_delegate.h"
#include "ui/compositor/layer_observer.h"
#include "ui/compositor/paint_recorder.h"
#include "ui/display/screen.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/linear_animation.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/vector2d_f.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/gfx/image/canvas_image_source.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/gfx/vector_icon_types.h"
#include "ui/views/animation/animation_builder.h"
#include "ui/views/view.h"
#include "ui/views/view_tracker.h"
#include "ui/views/widget/widget.h"

namespace elvind::motion {

namespace {

constexpr base::TimeDelta kLanding = base::Milliseconds(220);

SkColor Mix(SkColor a, SkColor b, float t) {
  auto ch = [t](int x, int y) {
    return static_cast<U8CPU>(std::lround(x + (y - x) * t));
  };
  return SkColorSetARGB(ch(SkColorGetA(a), SkColorGetA(b)),
                        ch(SkColorGetR(a), SkColorGetR(b)),
                        ch(SkColorGetG(a), SkColorGetG(b)),
                        ch(SkColorGetB(a), SkColorGetB(b)));
}

class Flight : public ::ui::LayerDelegate,
               public ::ui::LayerObserver,
               public gfx::AnimationDelegate {
 public:
  Flight(views::Widget* widget,
         FlightKind kind,
         const gfx::Point& from,
         const gfx::Point& to,
         base::OnceClosure on_landed)
      : kind_(kind),
        layer_(::ui::Layer::Create(::ui::LAYER_TEXTURED)),
        animation_(this),
        on_landed_(std::move(on_landed)) {
    parent_ = widget->GetLayer();
    // The layer covers the client area: in a window with invisible borders, or
    // a maximized one, it does not start where the window does.
    origin_ = widget->GetClientAreaBoundsInScreen().origin();
    from_ = gfx::PointF(from - origin_.OffsetFromOrigin());
    to_ = gfx::PointF(to - origin_.OffsetFromOrigin());
    // The first paint can come before the first step: it draws the head where
    // it starts (not in the window's corner), and the first step clears it.
    head_ = from_;
    gfx::RectF start(head_, gfx::SizeF());
    start.Outset(34);
    last_dirty_ = gfx::ToEnclosingRect(start);
    const float distance = (to_ - from_).Length();
    if (kind_ == FlightKind::kComet) {
      // A slight curve, different every time.
      bulge_ = static_cast<float>((base::RandDouble() - 0.5) * 0.24) *
               distance;
      flight_ = base::Milliseconds(
          std::clamp(480.0 + distance * 0.5, 650.0, 1100.0));
    } else {
      flight_ = kExtraLong;
    }
    layer_->SetBounds(gfx::Rect(parent_->bounds().size()));
    layer_->SetFillsBoundsOpaquely(false);
    layer_->set_delegate(this);
    parent_->Add(layer_.get());
    parent_->StackAtTop(layer_.get());
    parent_->AddObserver(this);
    animation_.SetDuration(flight_ + kLanding);
    StepPerFrame(animation_, widget);
    animation_.Start();
  }

  Flight(const Flight&) = delete;
  Flight& operator=(const Flight&) = delete;
  ~Flight() override { Detach(); }

 private:
  struct Sample {
    gfx::PointF p;
    double seconds;
  };

  double Seconds() const {
    return animation_.GetCurrentValue() * (flight_ + kLanding).InSecondsF();
  }

  // Where the head is at `s` (0 to 1 of the flight, already eased).
  gfx::PointF PathAt(double s) const {
    const gfx::Vector2dF d = to_ - from_;
    gfx::PointF p = from_ + gfx::ScaleVector2d(d, static_cast<float>(s));
    if (bulge_ != 0) {
      const float length = std::max(1.0f, d.Length());
      const gfx::Vector2dF normal(-d.y() / length, d.x() / length);
      // Straight in the last ~120 px.
      const float remaining = static_cast<float>((1 - s) * length);
      const float straighten = std::min(1.0f, remaining / 120.0f);
      const float b = bulge_ * static_cast<float>(4 * s * (1 - s)) *
                      straighten;
      p += gfx::ScaleVector2d(normal, b);
    }
    return p;
  }

  void Step() {
    const double seconds = Seconds();
    // How many 60ths of a second went by: the swerve is the same on every
    // screen.
    const double ticks = std::max(0.0, seconds - last_seconds_) * 60;
    last_seconds_ = seconds;
    const double t = std::min(1.0, seconds / flight_.InSecondsF());
    const double s = gfx::Tween::CalculateValue(
        kind_ == FlightKind::kStar ? kSoftTween : gfx::Tween::EASE_IN_OUT_2,
        t);
    gfx::PointF head = PathAt(s);

    if (kind_ == FlightKind::kComet && t < 1) {
      // The mouse pointer pushes the comet away: within 150 px it swerves
      // up to 70 px, and the swerve lingers before the path takes it back.
      constexpr float kReach = 150;
      constexpr float kMaxPush = 70;
      gfx::PointF cursor(display::Screen::Get()->GetCursorScreenPoint() -
                         origin_.OffsetFromOrigin());
      gfx::Vector2dF away = head + push_ - cursor;
      const float d = away.Length();
      if (d > 0.5f && d < kReach) {
        const float strength = (kReach - d) / kReach;
        const gfx::Vector2dF target =
            gfx::ScaleVector2d(away, strength * kMaxPush / d);
        push_ += gfx::ScaleVector2d(
            target - push_, static_cast<float>(1 - std::pow(0.65, ticks)));
      } else {
        // Out of reach: the swerve fades slowly.
        push_ = gfx::ScaleVector2d(
            push_, static_cast<float>(std::pow(0.94, ticks)));
      }
      // Always lands on the icon: the swerve closes in the last part.
      const float hold = static_cast<float>(std::min(1.0, (1 - s) / 0.35));
      head += gfx::ScaleVector2d(push_, hold);
    }
    head_ = head;
    if (t < 1) {
      trail_.push_back({head, seconds});
    }
    const double keep = kind_ == FlightKind::kStar ? 0.12 : 0.16;
    while (!trail_.empty() && seconds - trail_.front().seconds > keep) {
      trail_.erase(trail_.begin());
    }

    // Repaint only around what changed.
    gfx::RectF bounds(head_, gfx::SizeF());
    for (const Sample& sample : trail_) {
      bounds.Union(gfx::RectF(sample.p, gfx::SizeF(1, 1)));
    }
    bounds.Outset(kind_ == FlightKind::kStar ? 26 : 34);
    const gfx::Rect dirty = gfx::ToEnclosingRect(bounds);
    layer_->SchedulePaint(gfx::UnionRects(dirty, last_dirty_));
    last_dirty_ = dirty;

    if (t >= 1 && !landed_) {
      landed_ = true;
      if (on_landed_) {
        std::move(on_landed_).Run();
      }
    }
  }

  void PaintTrail(gfx::Canvas* canvas, double seconds, float width) {
    if (trail_.size() < 2) {
      return;
    }
    const double keep = kind_ == FlightKind::kStar ? 0.12 : 0.16;
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setStyle(cc::PaintFlags::kStroke_Style);
    flags.setStrokeCap(cc::PaintFlags::kRound_Cap);
    for (size_t i = 1; i < trail_.size(); ++i) {
      // 0 at the tail, 1 at the head.
      const float k = static_cast<float>(
          1 - std::clamp((seconds - trail_[i].seconds) / keep, 0.0, 1.0));
      const SkColor color =
          Mix(static_cast<SkColor>(kElioViolet),
              static_cast<SkColor>(kElioPeach), k);
      flags.setColor(SkColorSetA(color, static_cast<U8CPU>(200 * k)));
      flags.setStrokeWidth(std::max(0.5f, width * k));
      canvas->DrawLine(trail_[i - 1].p, trail_[i].p, flags);
    }
  }

  void PaintComet(gfx::Canvas* canvas, double seconds) {
    const double past = seconds - flight_.InSecondsF();
    PaintTrail(canvas, seconds, 10);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    if (past <= 0) {
      flags.setColor(SkColorSetA(static_cast<SkColor>(kElioPeach), 60));
      canvas->DrawCircle(head_, 16, flags);
      flags.setColor(SkColorSetA(static_cast<SkColor>(kElioPeach), 120));
      canvas->DrawCircle(head_, 10, flags);
      flags.setColor(static_cast<SkColor>(kElioPeach));
      canvas->DrawCircle(head_, 6, flags);
      flags.setColor(SkColorSetA(SK_ColorWHITE, 230));
      canvas->DrawCircle(head_, 2.8f, flags);
      return;
    }
    // Gone into the icon: a faint ring that closes on it.
    const float k = static_cast<float>(
        std::min(1.0, past / kLanding.InSecondsF()));
    flags.setStyle(cc::PaintFlags::kStroke_Style);
    flags.setStrokeWidth(1.5f);
    flags.setColor(SkColorSetA(static_cast<SkColor>(kElioPeach),
                               static_cast<U8CPU>(160 * (1 - k))));
    canvas->DrawCircle(head_, 10 - 4 * k, flags);
  }

  void PaintStar(gfx::Canvas* canvas, double seconds) {
    const double past = seconds - flight_.InSecondsF();
    PaintTrail(canvas, seconds, 4);
    float radius = 8;
    float alpha = 1;
    if (past > 0) {
      // Lands calmly: settles 0.92 to 1 while a faint glow fades.
      const float k = static_cast<float>(
          std::min(1.0, past / kLanding.InSecondsF()));
      const float e = static_cast<float>(
          gfx::Tween::CalculateValue(kSoftTween, k));
      radius = 8 * (0.92f + 0.08f * e);
      alpha = 1 - k;
      cc::PaintFlags glow;
      glow.setAntiAlias(true);
      glow.setColor(SkColorSetA(static_cast<SkColor>(kElioPeach),
                                static_cast<U8CPU>(90 * (1 - k))));
      canvas->DrawCircle(head_, 12 + 6 * e, glow);
    }
    SkPathBuilder star;
    for (int i = 0; i < 10; ++i) {
      const double a = -std::numbers::pi / 2 + i * std::numbers::pi / 5;
      const double r = (i % 2 == 0) ? radius : radius * 0.45;
      const SkPoint p = SkPoint::Make(
          static_cast<float>(head_.x() + r * std::cos(a)),
          static_cast<float>(head_.y() + r * std::sin(a)));
      if (i == 0) {
        star.moveTo(p);
      } else {
        star.lineTo(p);
      }
    }
    star.close();
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    const SkColor4f colors[] = {SkColor4f::FromColor(kElioViolet),
                                SkColor4f::FromColor(kElioPeach)};
    const SkPoint points[] = {
        SkPoint::Make(head_.x() - radius, head_.y() - radius),
        SkPoint::Make(head_.x() + radius, head_.y() + radius)};
    flags.setShader(cc::PaintShader::MakeLinearGradient(
        points, colors, nullptr, 2, SkTileMode::kClamp));
    flags.setAlphaf(alpha);
    canvas->DrawPath(star.detach(), flags);
  }

  // ::ui::LayerDelegate:
  void OnPaintLayer(const ::ui::PaintContext& context) override {
    ::ui::PaintRecorder recorder(context, layer_->size());
    const double seconds = Seconds();
    if (kind_ == FlightKind::kStar) {
      PaintStar(recorder.canvas(), seconds);
    } else {
      PaintComet(recorder.canvas(), seconds);
    }
  }
  void OnDeviceScaleFactorChanged(float old_device_scale_factor,
                                  float new_device_scale_factor) override {}

  // ::ui::LayerObserver:
  void LayerDestroyed(::ui::Layer* layer) override {
    parent_ = nullptr;
    on_landed_.Reset();
    animation_.set_delegate(nullptr);
    animation_.Stop();
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE,
                                                              this);
  }

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override {
    Step();
  }
  void AnimationEnded(const gfx::Animation* animation) override {
    Step();
    Detach();
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE,
                                                              this);
  }

  void Detach() {
    if (parent_) {
      parent_->RemoveObserver(this);
      parent_->Remove(layer_.get());
      parent_ = nullptr;
    }
  }

  const FlightKind kind_;
  std::unique_ptr<::ui::Layer> layer_;
  raw_ptr<::ui::Layer> parent_ = nullptr;
  gfx::Point origin_;
  gfx::PointF from_;
  gfx::PointF to_;
  float bulge_ = 0;
  base::TimeDelta flight_;
  gfx::PointF head_;
  gfx::Vector2dF push_;
  std::vector<Sample> trail_;
  gfx::Rect last_dirty_;
  bool landed_ = false;
  double last_seconds_ = 0;
  gfx::LinearAnimation animation_;
  base::OnceClosure on_landed_;
};

}  // namespace

void Fly(views::Widget* widget,
         FlightKind kind,
         const gfx::Point& from,
         const gfx::Point& to,
         base::OnceClosure on_landed) {
  if (!widget || !widget->GetLayer() || !ShouldAnimate()) {
    if (on_landed) {
      std::move(on_landed).Run();
    }
    return;
  }
  // Owns itself; see LayerDestroyed() and AnimationEnded().
  new Flight(widget, kind, from, to, std::move(on_landed));
}

namespace {

class ElioIconSource : public gfx::CanvasImageSource {
 public:
  ElioIconSource(const gfx::VectorIcon& icon, int size)
      : gfx::CanvasImageSource(gfx::Size(size, size)), icon_(icon) {}

  // gfx::CanvasImageSource:
  void Draw(gfx::Canvas* canvas) override {
    const int size = this->size().width();
    canvas->SaveLayerAlpha(255);
    gfx::PaintVectorIcon(canvas, *icon_, size, SK_ColorWHITE);
    // The gradient only where the icon is.
    cc::PaintFlags flags;
    const SkColor4f colors[] = {SkColor4f::FromColor(kElioViolet),
                                SkColor4f::FromColor(kElioPeach)};
    const SkPoint points[] = {SkPoint::Make(size * 0.15f, size * 0.15f),
                              SkPoint::Make(size * 0.85f, size * 0.85f)};
    flags.setShader(cc::PaintShader::MakeLinearGradient(
        points, colors, nullptr, 2, SkTileMode::kClamp));
    flags.setBlendMode(SkBlendMode::kSrcIn);
    canvas->DrawRect(gfx::RectF(size, size), flags);
    canvas->Restore();
  }

 private:
  const raw_ref<const gfx::VectorIcon> icon_;
};

}  // namespace

gfx::ImageSkia ElioIcon(const gfx::VectorIcon& icon, int size) {
  return gfx::CanvasImageSource::MakeImageSkia<ElioIconSource>(icon, size);
}

void Squash(views::View* icon) {
  if (!icon || !ShouldAnimate()) {
    return;
  }
  // (An icon over a ripple already has a layer.)
  const bool had_layer = !!icon->layer();
  if (!had_layer) {
    icon->SetPaintToLayer();
    icon->layer()->SetFillsBoundsOpaquely(false);
  }
  const float cx = icon->width() / 2.0f, cy = icon->height() / 2.0f;
  gfx::Transform squashed;
  squashed.Translate(cx, cy);
  squashed.Scale(0.7f, 1.2f);
  squashed.Translate(-cx, -cy);
  // The layer goes once it is over (later, not while the animation ends).
  auto [on_ended, on_aborted] = base::SplitOnceCallback(base::BindOnce(
      [](bool had_layer, std::unique_ptr<views::ViewTracker> tracker) {
        if (had_layer) {
          return;
        }
        base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
            FROM_HERE, base::BindOnce(
                           [](std::unique_ptr<views::ViewTracker> tracker) {
                             if (tracker->view()) {
                               tracker->view()->DestroyLayer();
                             }
                           },
                           std::move(tracker)));
      },
      had_layer, std::make_unique<views::ViewTracker>(icon)));
  views::AnimationBuilder()
      .OnEnded(std::move(on_ended))
      .OnAborted(std::move(on_aborted))
      .Once()
      .SetDuration(base::Milliseconds(160))
      .SetTransform(icon->layer(), squashed, gfx::Tween::EASE_OUT)
      .Then()
      .SetDuration(base::Milliseconds(290))
      .SetTransform(icon->layer(), gfx::Transform(), gfx::Tween::EASE_IN_OUT);
}

}  // namespace elvind::motion

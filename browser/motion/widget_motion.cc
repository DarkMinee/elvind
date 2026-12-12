// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/motion/widget_motion.h"

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/memory/ref_counted.h"
#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "ui/compositor/layer_tree_owner.h"
#include "elvind/motion/motion.h"
#include "elvind/motion/motion_tokens.h"
#include "base/memory/raw_ptr.h"
#include "base/rand_util.h"
#include "cc/paint/paint_flags.h"
#include "cc/paint/paint_shader.h"
#include "components/viz/common/frame_timing_details.h"
#include "ui/compositor/compositor.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/layer_delegate.h"
#include "ui/compositor/layer_observer.h"
#include "ui/compositor/paint_recorder.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/linear_animation.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rounded_corners_f.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/views/animation/animation_builder.h"
#include "ui/views/view.h"
#include "ui/views/view_tracker.h"
#include "ui/views/widget/widget.h"
#include "ui/aura/window.h"
#include "ui/wm/core/window_util.h"
#include "base/functional/callback_helpers.h"

namespace elvind::motion {

namespace {

// Runs `start` once the widget's next frame is on screen (a new window takes
// a moment to show), or after 150 ms if no frame comes; never twice.
void WhenOnScreen(views::Widget* widget, base::OnceClosure start) {
  auto once = base::MakeRefCounted<base::RefCountedData<base::OnceClosure>>(
      std::move(start));
  auto run = [](scoped_refptr<base::RefCountedData<base::OnceClosure>> once) {
    if (once->data) {
      std::move(once->data).Run();
    }
  };
  if (::ui::Compositor* compositor = widget->GetCompositor()) {
    compositor->RequestSuccessfulPresentationTimeForNextFrame(base::BindOnce(
        [](decltype(run) run,
           scoped_refptr<base::RefCountedData<base::OnceClosure>> once,
           const viz::FrameTimingDetails&) { run(once); },
        run, once));
  }
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE, base::BindOnce(run, once), base::Milliseconds(150));
}

void StartUnroll(base::WeakPtr<views::Widget> widget,
                 std::vector<std::unique_ptr<views::ViewTracker>> rows) {
  if (!widget || !widget->GetLayer()) {
    return;
  }
  ::ui::Layer* layer = widget->GetLayer();
  const gfx::Rect full(layer->bounds().size());
  views::AnimationBuilder()
      .OnEnded(base::BindOnce(
          [](base::WeakPtr<views::Widget> widget) {
            if (widget && widget->GetLayer()) {
              widget->GetLayer()->SetClipRect(gfx::Rect());
            }
          },
          widget))
      .Once()
      .SetDuration(kMedium)
      .SetClipRect(layer, full, kSoftTween)
      .SetOpacity(layer, 1.0f, kSoftTween);

  // 35 ms apart, closer in a long list: the last row starts within 280 ms.
  const base::TimeDelta step =
      std::min(kStagger, base::Milliseconds(280) /
                             std::max<int>(1, static_cast<int>(rows.size()) - 1));
  int index = 0;
  for (auto& tracker : rows) {
    views::View* child = tracker->view();
    if (!child || !child->layer()) {
      continue;
    }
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
        .Offset(base::Milliseconds(40) + step * index)
        .SetDuration(base::Milliseconds(220))
        .SetOpacity(child->layer(), 1.0f, kSoftTween)
        .SetTransform(child->layer(), gfx::Transform(), kSoftTween);
    ++index;
  }
}

}  // namespace

// No fade from Windows on top of our own animation, when the window is
// really there (never for a closing widget or one without its window).
void NoSystemFade(views::Widget* widget) {
  if (!widget || widget->IsClosed() || !widget->GetNativeWindow()) {
    return;
  }
  widget->SetVisibilityChangedAnimationsEnabled(false);
}

void Unroll(views::Widget* widget, views::View* rows) {
  if (!widget || !widget->GetLayer() || !ShouldAnimate()) {
    return;
  }
  // No fade from Windows on top of the unrolling.
  NoSystemFade(widget);
  // Folded from the first frame; it unrolls once it is on screen.
  ::ui::Layer* layer = widget->GetLayer();
  layer->SetClipRect(gfx::Rect(layer->bounds().width(), 1));
  layer->SetOpacity(0.6f);
  std::vector<std::unique_ptr<views::ViewTracker>> trackers;
  if (rows) {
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
      trackers.push_back(std::make_unique<views::ViewTracker>(child));
    }
  }
  WhenOnScreen(widget, base::BindOnce(&StartUnroll, widget->GetWeakPtr(),
                                      std::move(trackers)));
}

namespace {

// The mist: a layer over the whole window, painted for about a second.
class MistEffect : public ::ui::LayerDelegate,
                   public ::ui::LayerObserver,
                   public gfx::AnimationDelegate {
 public:
  // A new window is shown already under the mist (otherwise it would show
  // bare for a moment first): the mist swells for 250 ms and clears in
  // 600 ms.
  static constexpr double kRise = 0.25;
  static constexpr double kHold = 0.0;
  static constexpr double kClear = 0.60;

  explicit MistEffect(views::Widget* widget)
      : layer_(::ui::Layer::Create(::ui::LAYER_TEXTURED)) {
    parent_ = widget->GetLayer();
    layer_->SetBounds(gfx::Rect(parent_->bounds().size()));
    layer_->SetFillsBoundsOpaquely(false);
    layer_->set_delegate(this);
    parent_->Add(layer_.get());
    parent_->StackAtTop(layer_.get());
    parent_->AddObserver(this);
    for (Puff& puff : puffs_) {
      puff.x = static_cast<float>(base::RandDouble());
      puff.y = static_cast<float>(0.2 + base::RandDouble() * 0.8);
      puff.r = static_cast<float>(0.25 + base::RandDouble() * 0.35);
      puff.drift = static_cast<float>((base::RandDouble() - 0.5) * 0.12);
    }
    animation_.SetDuration(base::Seconds(kRise + kHold + kClear));
    // A new window takes a while to show its first frame: the mist starts
    // once it is on screen, otherwise it would be over before it is seen.
    if (::ui::Compositor* compositor = widget->GetCompositor()) {
      compositor->RequestSuccessfulPresentationTimeForNextFrame(
          base::BindOnce(
              [](base::WeakPtr<MistEffect> mist,
                 const viz::FrameTimingDetails&) {
                if (mist) {
                  mist->Start();
                }
              },
              weak_factory_.GetWeakPtr()));
      // In case no frame is ever presented (a hidden window).
      base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
          FROM_HERE,
          base::BindOnce(&MistEffect::Start, weak_factory_.GetWeakPtr()),
          base::Milliseconds(400));
    } else {
      Start();
    }
  }

  MistEffect(const MistEffect&) = delete;
  MistEffect& operator=(const MistEffect&) = delete;
  ~MistEffect() override { Detach(); }

 private:
  struct Puff {
    float x, y, r, drift;
  };

  void Start() {
    if (started_ || !parent_) {
      return;
    }
    started_ = true;
    layer_->SetBounds(gfx::Rect(parent_->bounds().size()));
    animation_.Start();
  }

  // ::ui::LayerDelegate:
  void OnPaintLayer(const ::ui::PaintContext& context) override {
    ::ui::PaintRecorder recorder(context, layer_->size());
    gfx::Canvas* canvas = recorder.canvas();
    const double s = animation_.GetCurrentValue() * (kRise + kHold + kClear);
    const float w = layer_->size().width();
    const float h = layer_->size().height();
    // How far the mist has risen (0 to 1) and how thick it still is.
    // Thick from the first frame; it only swells a little more.
    const double rise =
        0.85 + 0.15 * gfx::Tween::CalculateValue(kSoftTween,
                                                 std::min(1.0, s / kRise));
    const double clear =
        s < kRise + kHold
            ? 0
            : gfx::Tween::CalculateValue(
                  gfx::Tween::EASE_IN_OUT,
                  std::min(1.0, (s - kRise - kHold) / kClear));
    const float alpha = static_cast<float>(1 - clear);
    // The soft top edge of the mist sits above the window: all of it is
    // covered.
    const float top = static_cast<float>(-h * 0.3 * rise);
    constexpr SkColor kDeep = SkColorSetRGB(0x16, 0x0D, 0x2B);
    constexpr SkColor kViolet = SkColorSetRGB(0x3B, 0x22, 0x6E);
    {
      const SkColor4f colors[] = {SkColor4f::FromColor(SkColorSetA(kDeep, 0)),
                                  SkColor4f::FromColor(kDeep)};
      const SkPoint points[] = {SkPoint::Make(0, top),
                                SkPoint::Make(0, top + h * 0.3f)};
      cc::PaintFlags flags;
      flags.setShader(cc::PaintShader::MakeLinearGradient(
          points, colors, nullptr, 2, SkTileMode::kClamp));
      flags.setAlphaf(alpha);
      canvas->DrawRect(gfx::RectF(0, top, w, h - top + 1), flags);
    }
    // Slow violet puffs inside the mist.
    for (const Puff& puff : puffs_) {
      const float cx = (puff.x + puff.drift * static_cast<float>(s)) * w;
      const float cy = top + puff.y * (h - top) + h * 0.15f;
      const float r = puff.r * std::max(w, h) * 0.5f;
      const SkColor4f colors[] = {
          SkColor4f::FromColor(SkColorSetA(kViolet, 150)),
          SkColor4f::FromColor(SkColorSetA(kViolet, 0))};
      cc::PaintFlags flags;
      flags.setAntiAlias(true);
      flags.setShader(cc::PaintShader::MakeRadialGradient(
          SkPoint::Make(cx, cy), r, colors, nullptr, 2, SkTileMode::kClamp));
      flags.setAlphaf(alpha * static_cast<float>(rise));
      canvas->DrawCircle(gfx::PointF(cx, cy), r, flags);
    }
  }
  void OnDeviceScaleFactorChanged(float old_device_scale_factor,
                                  float new_device_scale_factor) override {}

  // ::ui::LayerObserver:
  void LayerDestroyed(::ui::Layer* layer) override {
    parent_ = nullptr;
    animation_.set_delegate(nullptr);
    animation_.Stop();
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE,
                                                              this);
  }

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override {
    // The window may still be growing to its final size (maximized).
    if (parent_ && layer_->bounds().size() != parent_->bounds().size()) {
      layer_->SetBounds(gfx::Rect(parent_->bounds().size()));
    }
    if (parent_) {
      parent_->StackAtTop(layer_.get());
    }
    layer_->SchedulePaint(gfx::Rect(layer_->size()));
  }
  void AnimationEnded(const gfx::Animation* animation) override {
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

  std::unique_ptr<::ui::Layer> layer_;
  raw_ptr<::ui::Layer> parent_ = nullptr;
  Puff puffs_[6];
  bool started_ = false;
  gfx::LinearAnimation animation_{this};
  base::WeakPtrFactory<MistEffect> weak_factory_{this};
};

}  // namespace

void DropIn(views::Widget* widget) {
  if (!widget || !widget->GetLayer() || !ShouldAnimate()) {
    return;
  }
  ::ui::Layer* layer = widget->GetLayer();
  const gfx::Size size = layer->bounds().size();
  if (size.IsEmpty()) {
    return;
  }
  NoSystemFade(widget);
  // A drop: narrow and round, hanging from the middle of the top edge.
  constexpr float kDropWidth = 0.10f;
  constexpr float kDropHeight = 0.16f;
  gfx::Transform drop;
  drop.Translate(size.width() / 2.0f, -6);
  drop.Scale(kDropWidth, kDropHeight);
  drop.Translate(-size.width() / 2.0f, 0);
  layer->SetTransform(drop);
  // Rounded in the layer's own space, so that once scaled it is round.
  const float radius = std::min(size.width() * kDropWidth,
                                size.height() * kDropHeight) /
                       2;
  layer->SetRoundedCornerRadius(gfx::RoundedCornersF(
      radius / kDropWidth > size.height() / 2.0f ? size.height() / 2.0f
                                                  : radius / kDropWidth));
  layer->SetOpacity(0.5f);
  WhenOnScreen(
      widget,
      base::BindOnce(
          [](base::WeakPtr<views::Widget> widget) {
            if (!widget || !widget->GetLayer()) {
              return;
            }
            ::ui::Layer* layer = widget->GetLayer();
            views::AnimationBuilder()
                .OnEnded(base::BindOnce(
                    [](base::WeakPtr<views::Widget> widget) {
                      if (widget && widget->GetLayer()) {
                        widget->GetLayer()->SetRoundedCornerRadius(
                            gfx::RoundedCornersF());
                      }
                    },
                    widget))
                .Once()
                .SetDuration(kMedium)
                .SetTransform(layer, gfx::Transform(), kSoftTween)
                .SetRoundedCorners(layer, gfx::RoundedCornersF(12), kSoftTween)
                .SetOpacity(layer, 1.0f, kSoftTween);
          },
          widget->GetWeakPtr()));
}

void Mist(views::Widget* widget) {
  if (!widget || !widget->GetLayer() || !ShouldAnimate()) {
    return;
  }
  // Owns itself; see LayerDestroyed() and AnimationEnded().
  new MistEffect(widget);
}

namespace {

// A mask on the page's layer: a circle that grows from under the tab.
class CircleMask : public ::ui::LayerDelegate,
                   public ::ui::LayerObserver,
                   public gfx::AnimationDelegate {
 public:
  CircleMask(::ui::Layer* layer,
             const gfx::Point& center,
             std::unique_ptr<::ui::LayerTreeOwner> below,
             base::RepeatingCallback<bool()> ready)
      : layer_(layer),
        center_(center),
        below_(std::move(below)),
        ready_(std::move(ready)),
        animation_(this) {
    mask_ = ::ui::Layer::Create(::ui::LAYER_TEXTURED);
    mask_->set_delegate(this);
    mask_->SetFillsBoundsOpaquely(false);
    mask_->SetBounds(gfx::Rect(layer->bounds().size()));
    layer_->SetMaskLayer(mask_->AsTextured());
    layer_->AddObserver(this);
    // The page shown before stays under the new one until it is covered.
    if (below_ && below_->root() && layer_->parent()) {
      layer_->parent()->Add(below_->root());
      layer_->parent()->StackBelow(below_->root(), layer_.get());
    }
    animation_.SetDuration(base::Milliseconds(420));
    waited_ = base::TimeTicks::Now();
    if (!ready_ || ready_.Run()) {
      animation_.Start();
    } else {
      wait_timer_.Start(FROM_HERE, base::Milliseconds(16), this,
                        &CircleMask::CheckReady);
    }
  }
  ~CircleMask() override { Detach(); }

 private:
  void CheckReady() {
    if (!layer_) {
      return;
    }
    if (ready_.Run() ||
        base::TimeTicks::Now() - waited_ > base::Milliseconds(2500)) {
      wait_timer_.Stop();
      animation_.Start();
    }
  }
  void Detach() {
    wait_timer_.Stop();
    if (layer_) {
      layer_->RemoveObserver(this);
      layer_->SetMaskLayer(nullptr);
      layer_ = nullptr;
    }
    below_.reset();
  }
  void Done() {
    animation_.set_delegate(nullptr);
    Detach();
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE,
                                                              this);
  }

  // ::ui::LayerDelegate:
  void OnPaintLayer(const ::ui::PaintContext& context) override {
    ::ui::PaintRecorder recorder(context, mask_->size());
    const gfx::Size size = mask_->size();
    // To the farthest corner, and a little past it.
    float far = 0;
    for (const gfx::Point& corner :
         {gfx::Point(0, 0), gfx::Point(size.width(), 0),
          gfx::Point(0, size.height()),
          gfx::Point(size.width(), size.height())}) {
      far = std::max(far, static_cast<float>(
                              (corner - center_).Length()));
    }
    const double e = gfx::Tween::CalculateValue(
        gfx::Tween::ACCEL_20_DECEL_100, animation_.GetCurrentValue());
    if (e <= 0) {
      return;
    }
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(SK_ColorBLACK);
    recorder.canvas()->DrawCircle(gfx::PointF(center_),
                                  static_cast<float>(far * 1.05 * e), flags);
  }
  void OnDeviceScaleFactorChanged(float, float) override {}

  // ::ui::LayerObserver:
  void LayerDestroyed(::ui::Layer* layer) override {
    layer_ = nullptr;
    Done();
  }

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override {
    if (layer_) {
      mask_->SetBounds(gfx::Rect(layer_->bounds().size()));
    }
    mask_->SchedulePaint(gfx::Rect(mask_->size()));
  }
  void AnimationEnded(const gfx::Animation* animation) override { Done(); }

  raw_ptr<::ui::Layer> layer_;
  const gfx::Point center_;
  std::unique_ptr<::ui::LayerTreeOwner> below_;
  base::RepeatingCallback<bool()> ready_;
  std::unique_ptr<::ui::Layer> mask_;
  gfx::LinearAnimation animation_;
  base::RepeatingTimer wait_timer_;
  base::TimeTicks waited_;
};

}  // namespace

void CircleReveal(::ui::Layer* layer,
                  const gfx::Point& center,
                  std::unique_ptr<::ui::LayerTreeOwner> below,
                  base::RepeatingCallback<bool()> ready) {
  if (!layer || layer->bounds().IsEmpty() || !ShouldAnimate()) {
    return;
  }
  new CircleMask(layer, center, std::move(below), std::move(ready));
}

namespace {

// A copy of what `widget` shows now, moved over its parent window at the same
// place on screen, so that it can animate there while the widget itself
// hides at once. Returns null when there is nothing to copy.
std::unique_ptr<::ui::LayerTreeOwner> CopyOverParent(views::Widget* widget,
                                                     gfx::Rect* bounds) {
  if (!widget || !widget->IsVisible() || !ShouldAnimate() ||
      !widget->parent()) {
    return nullptr;
  }
  views::Widget* host = widget->parent()->GetTopLevelWidget();
  aura::Window* from = widget->GetNativeWindow();
  aura::Window* to = host ? host->GetNativeWindow() : nullptr;
  if (!from || !to || !from->layer() || !to->layer()) {
    return nullptr;
  }
  const gfx::Rect screen = from->GetBoundsInScreen();
  std::unique_ptr<::ui::LayerTreeOwner> copy = wm::RecreateLayers(from);
  if (!copy || !copy->root()) {
    return nullptr;
  }
  ::ui::Layer* layer = copy->root();
  if (layer->parent()) {
    layer->parent()->Remove(layer);
  }
  to->layer()->Add(layer);
  to->layer()->StackAtTop(layer);
  *bounds = gfx::Rect(
      screen.origin() - to->GetBoundsInScreen().OffsetFromOrigin(),
      screen.size());
  layer->SetBounds(*bounds);
  layer->SetVisible(true);
  layer->SetOpacity(1.0f);
  return copy;
}

// Two callbacks, for the end and the abort of an animation: the first one
// run deletes `copy`.
std::pair<base::OnceClosure, base::OnceClosure> DeleteWhenDone(
    std::unique_ptr<::ui::LayerTreeOwner> copy) {
  return base::SplitOnceCallback(base::BindOnce(
      [](std::unique_ptr<::ui::LayerTreeOwner>) {}, std::move(copy)));
}

// Scales by `scale` around `pivot` (in the layer's coordinates).
gfx::Transform ScaleAround(const gfx::Point& pivot, float scale) {
  gfx::Transform t;
  t.Translate(pivot.x(), pivot.y());
  t.Scale(scale, scale);
  t.Translate(-pivot.x(), -pivot.y());
  return t;
}

}  // namespace

void FoldUp(views::Widget* widget) {
  gfx::Rect bounds;
  std::unique_ptr<::ui::LayerTreeOwner> copy = CopyOverParent(widget, &bounds);
  if (!copy) {
    return;
  }
  ::ui::Layer* layer = copy->root();
  layer->SetClipRect(gfx::Rect(bounds.size()));
  auto [on_ended, on_aborted] = DeleteWhenDone(std::move(copy));
  views::AnimationBuilder()
      .OnEnded(std::move(on_ended))
      .OnAborted(std::move(on_aborted))
      .Once()
      .SetDuration(base::Milliseconds(220))
      // (An empty clip rect means no clip: keep one row, then fade it out.)
      .SetClipRect(layer, gfx::Rect(bounds.width(), 1), kSoftTween)
      .SetOpacity(layer, 0.0f, gfx::Tween::EASE_IN);
}

void GrowFrom(views::Widget* widget, const gfx::Point& screen_point) {
  if (!widget || !widget->GetLayer() || !ShouldAnimate()) {
    return;
  }
  ::ui::Layer* layer = widget->GetLayer();
  const gfx::Point pivot =
      screen_point - widget->GetWindowBoundsInScreen().OffsetFromOrigin();
  // No fade from Windows on top; small at the icon from the first frame, it
  // grows once it is on screen.
  NoSystemFade(widget);
  layer->SetTransform(ScaleAround(pivot, 0.12f));
  layer->SetOpacity(0.0f);
  WhenOnScreen(
      widget, base::BindOnce(
                  [](base::WeakPtr<views::Widget> widget) {
                    if (!widget || !widget->GetLayer()) {
                      return;
                    }
                    ::ui::Layer* layer = widget->GetLayer();
                    views::AnimationBuilder()
                        .Once()
                        .SetDuration(base::Milliseconds(280))
                        .SetTransform(layer, gfx::Transform(), kSoftTween)
                        .SetOpacity(layer, 1.0f, gfx::Tween::EASE_OUT);
                  },
                  widget->GetWeakPtr()));
}

void ShrinkInto(views::Widget* widget, const gfx::Point& screen_point) {
  if (!widget) {
    return;
  }
  const gfx::Point pivot =
      screen_point - widget->GetWindowBoundsInScreen().OffsetFromOrigin();
  gfx::Rect bounds;
  std::unique_ptr<::ui::LayerTreeOwner> copy = CopyOverParent(widget, &bounds);
  if (!copy) {
    return;
  }
  ::ui::Layer* layer = copy->root();
  auto [on_ended, on_aborted] = DeleteWhenDone(std::move(copy));
  views::AnimationBuilder()
      .OnEnded(std::move(on_ended))
      .OnAborted(std::move(on_aborted))
      .Once()
      .SetDuration(base::Milliseconds(240))
      .SetTransform(layer, ScaleAround(pivot, 0.08f), kSoftTween)
      .SetOpacity(layer, 0.0f, gfx::Tween::EASE_IN);
}

}  // namespace elvind::motion

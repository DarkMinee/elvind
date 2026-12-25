// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/tabs/tab_motion.h"

#include <algorithm>
#include "ui/views/paint_info.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/compositor/paint_context.h"
#include "cc/paint/display_item_list.h"
#include "ui/base/class_property.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/size_conversions.h"
#include "ui/gfx/geometry/vector2d_conversions.h"
#include "ui/gfx/geometry/vector2d_f.h"
#include "ui/compositor/compositor.h"
#include "components/viz/common/frame_timing_details.h"
#include "base/memory/weak_ptr.h"
#include <cmath>
#include <map>
#include <memory>
#include <utility>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/task/sequenced_task_runner.h"
#include "base/scoped_observation.h"
#include "base/time/time.h"
#include "elvind/motion/motion.h"
#include "elvind/motion/motion_tokens.h"
#include "elvind/motion/per_frame.h"
#include "elvind/tabs/liquid.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkCanvas.h"
#include "base/rand_util.h"
#include "cc/paint/color_filter.h"
#include "cc/paint/paint_filter.h"
#include "cc/paint/paint_flags.h"
#include "base/functional/bind.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/layer_animator.h"
#include "ui/compositor/layer_solid_color.h"
#include "ui/gfx/geometry/rounded_corners_f.h"
#include "ui/compositor/layer_delegate.h"
#include "ui/compositor/layer_observer.h"
#include "ui/compositor/paint_recorder.h"
#include "ui/compositor/transform_recorder.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/linear_animation.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/geometry/linear_gradient.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/views/animation/animation_builder.h"
#include "ui/views/animation/ink_drop.h"
#include "ui/views/view_utils.h"
#include "ui/views/view.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/view_observer.h"
#include "ui/views/widget/widget.h"

namespace elvind::tabs {

namespace {

// What has a layer of its own (the icon of a bookmark) would be missing from a
// picture of `view`. `view` is about to go: it paints everything itself now.
void Flatten(views::View* view) {
  for (views::View* child : view->children()) {
    if (views::IsViewClass<views::InkDropContainerView>(child)) {
      continue;
    }
    if (child->layer()) {
      child->DestroyLayer();
    }
    Flatten(child);
  }
}

// The view is only there while its slot closes: something else is drawn.
DEFINE_UI_CLASS_PROPERTY_KEY(bool, kDissolved, false)

// The dust of a closing tab, as in the preview ("Polvere", E1): the tab is
// wiped away from the left in 450 ms and, where the edge passes, turns into
// tiny grains of its colours that the wind carries up and to the right,
// wobbling, for 400-650 ms each; one second in all.
//
// Chromium deletes the tab when its slot has closed (260 ms), before the
// wipe is over: the dust keeps the tab's last frame (its old layer) and
// wipes that, so the effect is never cut short.
class DustBurst : public ::ui::LayerDelegate,
                  public ::ui::LayerObserver,
                  public gfx::AnimationDelegate {
 public:
  static constexpr base::TimeDelta kDuration = base::Milliseconds(1000);
  // The wipe lasts this share of the second.
  static constexpr float kStripSweep = 0.45f;
  // In a column the tab below comes up under all of it at once.
  static constexpr float kColumnSweep = 0.25f;

  static void Start(views::View* view, Place place) {
    if (!view || !motion::ShouldAnimate() || view->bounds().IsEmpty()) {
      return;
    }
    if (place != Place::kStrip &&
        (!view->GetWidget() || view->GetVisibleBounds().IsEmpty())) {
      // Scrolled out of the column.
      return;
    }
    new DustBurst(view, place);
  }

  DustBurst(const DustBurst&) = delete;
  DustBurst& operator=(const DustBurst&) = delete;
  ~DustBurst() override { Detach(); }

 private:
  struct Grain {
    float x, y;     // In the tab.
    float delay;    // Seconds before it leaves.
    float life;     // Seconds it flies.
    float vx, vy;   // DIP over its whole life.
    float phase;
    float size;
    SkColor color;
  };

  DustBurst(views::View* view, Place place)
      : to_left_(place == Place::kColumnOnRight),
        sweep_(place == Place::kStrip ? kStripSweep : kColumnSweep),
        animation_(this) {
    // Where the tab is: its own layer gives the place in the layer tree.
    if (!view->layer()) {
      view->SetPaintToLayer();
      view->layer()->SetFillsBoundsOpaquely(false);
    }
    ::ui::Layer* tab_layer = view->layer();
    parent_ = tab_layer->parent();
    gfx::Rect tab = tab_layer->bounds();
    if (place != Place::kStrip) {
      parent_ = view->GetWidget()->GetLayer();
      tab = view->ConvertRectToWidget(view->GetLocalBounds());
      tab_clip_ = view->GetVisibleBounds();
      view->SetProperty(kDissolved, true);
    } else {
      tab_clip_ = gfx::Rect(tab.size());
    }
    if (!parent_ || tab.IsEmpty()) {
      base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE,
                                                                this);
      return;
    }
    // The tab as it is now, at its full width: kept and wiped by us, while
    // the tab itself (closing its slot) is no longer drawn.
    Flatten(view);
    {
      auto list = base::MakeRefCounted<cc::DisplayItemList>();
      ::ui::PaintContext context(list.get(), 1.0f, gfx::Rect(tab.size()),
                                 /*is_pixel_canvas=*/false);
      view->Paint(views::PaintInfo::CreateRootPaintInfo(context, tab.size()));
      list->Finalize();
      tab_record_ = list->paint_op_buffer().DeepCopyAsRecord();
    }
    tab_width_ = tab.width();
    tab_layer->SetOpacity(0);
    parent_->AddObserver(this);

    // Room for the grains: up to 170 DIP to the right, 34 up.
    constexpr int kRight = 175, kUp = 34, kDown = 6;
    origin_ = gfx::Vector2dF(to_left_ ? kRight : 0, kUp);
    layer_ = ::ui::Layer::Create(::ui::LAYER_TEXTURED);
    layer_->SetBounds(gfx::Rect(tab.x() - static_cast<int>(origin_.x()),
                                tab.y() - kUp, tab.width() + kRight,
                                tab.height() + kUp + kDown));
    layer_->SetFillsBoundsOpaquely(false);
    layer_->set_delegate(this);
    parent_->Add(layer_.get());
    parent_->StackAtTop(layer_.get());

    const float w = tab.width(), h = tab.height();
    // The tab as a picture: each grain takes the colour of its pixel.
    SkBitmap pixels;
    pixels.allocN32Pixels(tab.width(), tab.height());
    pixels.eraseColor(SK_ColorTRANSPARENT);
    SkCanvas pixel_canvas(pixels);
    tab_record_.Playback(&pixel_canvas);
    const int count = std::clamp(static_cast<int>(w * h / 5), 200, 2400);
    grains_.reserve(count);
    for (int n = 0; n < count; ++n) {
      Grain g;
      // Where there is nothing (around the icon and the title of a tab that
      // is not the active one) no grain leaves.
      int tries = 0;
      do {
        g.x = static_cast<float>(base::RandDouble() * w);
        g.y = static_cast<float>(base::RandDouble() * h);
        g.color =
            pixels.getColor(std::min(static_cast<int>(g.x), tab.width() - 1),
                            std::min(static_cast<int>(g.y), tab.height() - 1));
      } while (SkColorGetA(g.color) < 40 && ++tries < 4);
      if (SkColorGetA(g.color) < 40 ||
          !tab_clip_.Contains(static_cast<int>(g.x), static_cast<int>(g.y))) {
        continue;
      }
      g.delay = (to_left_ ? w - g.x : g.x) / w * sweep_ +
                static_cast<float>(base::RandDouble()) * .03f;
      g.life = .4f + static_cast<float>(base::RandDouble()) * .25f;
      g.vx = (50 + static_cast<float>(base::RandDouble()) * 110) *
             (to_left_ ? -1 : 1);
      g.vy = -6 - static_cast<float>(base::RandDouble()) * 22;
      g.phase = static_cast<float>(base::RandDouble() * 6.3);
      g.size = .8f + static_cast<float>(base::RandDouble()) * 1.2f;
      grains_.push_back(g);
    }
    animation_.SetDuration(kDuration);
    motion::StepPerFrame(animation_, view->GetWidget());
    animation_.Start();
  }

  void Detach() {
    if (parent_) {
      parent_->RemoveObserver(this);
      if (layer_) {
        parent_->Remove(layer_.get());
      }
      parent_ = nullptr;
    }
  }

  // ::ui::LayerDelegate:
  void OnPaintLayer(const ::ui::PaintContext& context) override {
    ::ui::PaintRecorder recorder(context, layer_->size());
    gfx::Canvas* canvas = recorder.canvas();
    const float t = static_cast<float>(animation_.GetCurrentValue() *
                                       kDuration.InSecondsF());
    // The tab, wiped from the left at an even pace.
    const float cut = tab_width_ * std::min(1.0f, t / sweep_);
    if (cut < tab_width_) {
      gfx::ScopedCanvas scoped(canvas);
      canvas->Translate(gfx::ToRoundedVector2d(origin_));
      canvas->ClipRect(tab_clip_);
      canvas->ClipRect(gfx::RectF(to_left_ ? 0 : cut, 0, tab_width_ - cut,
                                  layer_->size().height()));
      canvas->sk_canvas()->drawPicture(tab_record_);
    }
    cc::PaintFlags flags;
    for (const Grain& g : grains_) {
      const float k = (t - g.delay) / g.life;
      if (k <= 0 || k >= 1) {
        continue;
      }
      const float e = std::pow(k, 1.3f);
      flags.setColor(
          SkColorSetA(g.color, static_cast<U8CPU>(SkColorGetA(g.color) *
                                                  (1 - k) * .95f)));
      const float x = g.x + g.vx * e + std::sin(k * 7 + g.phase) * 4 * k;
      const float y = g.y + g.vy * e + std::cos(k * 6 + g.phase) * 3 * k;
      canvas->DrawRect(
          gfx::RectF(x + origin_.x(), y + origin_.y(), g.size, g.size), flags);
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
    layer_->SchedulePaint(gfx::Rect(layer_->size()));
  }
  void AnimationEnded(const gfx::Animation* animation) override {
    Detach();
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE,
                                                              this);
  }

  // Whether the wind blows to the left.
  const bool to_left_;
  const float sweep_;
  cc::PaintRecord tab_record_;
  int tab_width_ = 0;
  // The part of the tab that could be seen.
  gfx::Rect tab_clip_;
  std::unique_ptr<::ui::Layer> layer_;
  raw_ptr<::ui::Layer> parent_ = nullptr;
  gfx::Vector2dF origin_;
  std::vector<Grain> grains_;
  gfx::LinearAnimation animation_;
};

// Lives while its effect runs, or until the view goes away.
class TabEffect : public gfx::AnimationDelegate, public views::ViewObserver {
 public:
  enum class Kind { kFocusIn, kNone };

  static void Start(views::View* view,
                    Kind kind,
                    base::TimeDelta delay = base::TimeDelta()) {
    if (!view || !motion::ShouldAnimate()) {
      return;
    }
    // A tab closed while it opens: the opening stops where it is.
    if (auto it = Running().find(view); it != Running().end()) {
      it->second->Finish();
    }
    if (kind == Kind::kNone) {
      return;
    }
    new TabEffect(view, kind, delay);
  }

  static bool Owns(views::View* view, bool leave) {
    auto it = Running().find(view);
    if (it == Running().end()) {
      return false;
    }
    if (leave) {
      it->second->had_layer_ = false;
    }
    return true;
  }

  TabEffect(const TabEffect&) = delete;
  TabEffect& operator=(const TabEffect&) = delete;
  ~TabEffect() override = default;

 private:
  TabEffect(views::View* view, Kind kind, base::TimeDelta delay)
      : view_(view),
        kind_(kind),
        delay_ms_(delay.InMillisecondsF() + 40),
        animation_(this) {
    observation_.Observe(view);
    Running()[view] = this;
    had_layer_ = !!view->layer();
    if (!had_layer_) {
      view->SetPaintToLayer();
      view->layer()->SetFillsBoundsOpaquely(false);
    }
    animation_.SetDuration(base::Milliseconds(delay_ms_ + 360));
    Apply(0);
    motion::StepPerFrame(animation_, view->GetWidget());
    animation_.Start();
  }

  static std::map<views::View*, TabEffect*>& Running() {
    static base::NoDestructor<std::map<views::View*, TabEffect*>> running;
    return *running;
  }

  void Apply(double t) {
    ::ui::Layer* layer = view_->layer();
    if (!layer) {
      return;
    }
    const float w = view_->width();
    const float h = view_->height();
    if (kind_ == Kind::kFocusIn) {
      // 40 ms of nothing, then 360 ms.
      const double local =
          std::clamp((t * (delay_ms_ + 360) - delay_ms_) / 360, 0.0, 1.0);
      const double e = gfx::Tween::CalculateValue(motion::kSoftTween, local);
      layer->SetOpacity(static_cast<float>(e));
      layer->SetLayerBlur(static_cast<float>(10 * (1 - e)));
      const float s = static_cast<float>(0.94 + 0.06 * e);
      gfx::Transform transform;
      transform.Translate(w / 2, h / 2);
      transform.Scale(s, s);
      transform.Translate(-w / 2, -h / 2);
      layer->SetTransform(transform);
    }
  }

  void Finish() {
    if (finished_) {
      return;
    }
    finished_ = true;
    observation_.Reset();
    Running().erase(view_);
    animation_.set_delegate(nullptr);
    animation_.Stop();
    if (::ui::Layer* layer = view_->layer()) {
      layer->SetOpacity(1);
      layer->SetLayerBlur(0);
      layer->SetTransform(gfx::Transform());
      layer->SetGradientMask(gfx::LinearGradient());
      if (!had_layer_) {
        view_->DestroyLayer();
      }
    }
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE,
                                                              this);
  }

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override {
    Apply(animation_.GetCurrentValue());
  }
  void AnimationEnded(const gfx::Animation* animation) override { Finish(); }
  void AnimationCanceled(const gfx::Animation* animation) override {
    Finish();
  }

  // views::ViewObserver:
  void OnViewIsDeleting(views::View* view) override {
    finished_ = true;
    observation_.Reset();
    Running().erase(view_);
    animation_.set_delegate(nullptr);
    animation_.Stop();
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE,
                                                              this);
  }

  const raw_ptr<views::View> view_;
  const Kind kind_;
  const double delay_ms_;
  bool had_layer_ = false;
  bool finished_ = false;
  gfx::LinearAnimation animation_;
  base::ScopedObservation<views::View, views::ViewObserver> observation_{this};
};

// The lift of a dragged tab: a soft shadow under it and the tab 2 px up.
class LiftEffect : public views::ViewObserver, public gfx::AnimationDelegate {
 public:
  static std::map<views::View*, LiftEffect*>& Lifted() {
    static base::NoDestructor<std::map<views::View*, LiftEffect*>> lifted;
    return *lifted;
  }

  // `carried`: see MoveCarried().
  explicit LiftEffect(views::View* view, bool carried = false)
      : view_(view),
        carried_(carried),
        shadow_(::ui::Layer::Create(::ui::LAYER_SOLID_COLOR)) {
    Lifted()[view] = this;
    observation_.Observe(view);
    had_layer_ = !!view->layer();
    if (!had_layer_) {
      view->SetPaintToLayer();
      view->layer()->SetFillsBoundsOpaquely(false);
    }
    shadow_->AsSolidColor()->SetColor(
        SkColor4f::FromColor(SkColorSetA(SK_ColorBLACK, 150)));
    shadow_->SetLayerBlur(10);
    shadow_->SetRoundedCornerRadius(gfx::RoundedCornersF(8));
    shadow_->SetOpacity(0);
    gfx::Transform down;
    down.Translate(0, 6);
    shadow_->SetTransform(down);
    view->AddLayerToRegion(shadow_.get(), views::LayerRegion::kBelow);
    if (carried) {
      LiftTo(1, base::Milliseconds(160));
      return;
    }
    // Up 4 px and 3% larger, around the tab's centre.
    const gfx::Size size = view->size();
    gfx::Transform up;
    up.Translate(size.width() / 2.0f, size.height() / 2.0f - 4);
    up.Scale(1.03f, 1.03f);
    up.Translate(-size.width() / 2.0f, -size.height() / 2.0f);
    views::AnimationBuilder()
        .Once()
        .SetDuration(base::Milliseconds(160))
        .SetOpacity(shadow_.get(), 1.0f, motion::kSoftTween)
        .SetTransform(view->layer(), up, motion::kSoftTween);
  }

  LiftEffect(const LiftEffect&) = delete;
  LiftEffect& operator=(const LiftEffect&) = delete;
  ~LiftEffect() override {
    if (view_) {
      Lifted().erase(view_);
    }
  }

  void Hide(bool hidden) {
    hidden_ = hidden;
    shadow_->SetOpacity(hidden ? 0 : lift_);
  }

  void LeaveLayer() { had_layer_ = false; }

  void MoveTo(const gfx::Transform& where, const gfx::RectF& body) {
    where_ = where;
    body_ = body;
    Carry();
  }

  void LiftAgain() {
    if (to_ != 1) {
      LiftTo(1, base::Milliseconds(160));
    }
  }

  // Settles back, then goes away.
  void Drop() {
    if (carried_ && view_) {
      LiftTo(0, motion::kShort);
      return;
    }
    if (!view_ || !view_->layer()) {
      Finish();
      return;
    }
    views::AnimationBuilder()
        .OnEnded(base::BindOnce(&LiftEffect::Finish, base::Unretained(this)))
        .OnAborted(base::BindOnce(&LiftEffect::Finish, base::Unretained(this)))
        .Once()
        .SetDuration(motion::kShort)
        .SetOpacity(shadow_.get(), 0.0f, motion::kSoftTween)
        .SetTransform(view_->layer(), gfx::Transform(), motion::kSoftTween);
  }

 private:
  void LiftTo(float to, base::TimeDelta duration) {
    from_ = lift_;
    to_ = to;
    animation_.Stop();
    animation_.SetDuration(duration);
    motion::StepPerFrame(animation_, view_->GetWidget());
    animation_.Start();
  }

  void Carry() {
    if (!view_) {
      return;
    }
    const gfx::PointF middle = body_.CenterPoint();
    const float scale = 1 + 0.03f * lift_;
    gfx::Transform place = where_;
    place.Translate(middle.x(), middle.y() - 4 * lift_);
    place.Scale(scale, scale);
    place.Translate(-middle.x(), -middle.y());
    // This gives the same transform to the shadow, that has its own.
    view_->SetTransform(place);
    if (!view_->layer()) {
      return;
    }
    shadow_->SetBounds(gfx::Rect(view_->layer()->bounds().origin(),
                                 gfx::ToRoundedSize(body_.size())));
    gfx::Transform below = place;
    below.Translate(body_.x(), body_.y() + 6);
    shadow_->SetTransform(below);
    shadow_->SetOpacity(hidden_ ? 0 : lift_);
  }

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override {
    lift_ = gfx::Tween::FloatValueBetween(
        gfx::Tween::CalculateValue(motion::kSoftTween,
                                   animation->GetCurrentValue()),
        from_, to_);
    Carry();
  }
  void AnimationEnded(const gfx::Animation* animation) override {
    lift_ = to_;
    Carry();
    if (to_ == 0) {
      Finish();
    }
  }

  void Finish() {
    if (finished_) {
      return;
    }
    finished_ = true;
    animation_.set_delegate(nullptr);
    animation_.Stop();
    if (view_) {
      Lifted().erase(view_);
      views::View* view = view_;
      observation_.Reset();
      view_ = nullptr;
      view->RemoveLayerFromRegions(shadow_.get());
      if (carried_) {
        view->SetTransform(gfx::Transform());
      }
      if (view->layer()) {
        view->layer()->SetTransform(gfx::Transform());
        if (!had_layer_) {
          view->DestroyLayer();
        }
      }
    }
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE,
                                                              this);
  }

  // views::ViewObserver:
  void OnViewIsDeleting(views::View* view) override {
    Lifted().erase(view_);
    observation_.Reset();
    view_ = nullptr;
    if (carried_) {
      Finish();
      return;
    }
    shadow_->GetAnimator()->AbortAllAnimations();
  }

  raw_ptr<views::View> view_;
  const bool carried_;
  bool hidden_ = false;
  // How far it is lifted, from 0 to 1, when it is carried.
  float lift_ = 0;
  float from_ = 0;
  float to_ = 0;
  gfx::Transform where_;
  gfx::RectF body_;
  gfx::LinearAnimation animation_{this};
  std::unique_ptr<::ui::Layer> shadow_;
  bool had_layer_ = false;
  bool finished_ = false;
  base::ScopedObservation<views::View, views::ViewObserver> observation_{
      this};
};

// The piece that comes off a tab being duplicated, as in the preview
// ("dup-goccia"): shapes of one colour, blurred and cut at a threshold, so
// that close ones flow together like drops. It is drawn on top of the window
// (the strip would cut it), with a picture of the tab as it was: the tab is
// no longer the active one at once, here it fades to that.
class PieceEffect : public ::ui::LayerDelegate,
                    public ::ui::LayerObserver,
                    public gfx::AnimationDelegate {
 public:
  static constexpr float kSwell = 170;
  static constexpr float kSlide = 440;
  static constexpr int kSide = 24;

  PieceEffect(views::View* source,
              views::View* copy,
              const gfx::RectF& body,
              float radius,
              Duplicated what,
              base::RepeatingCallback<SkColor()> color,
              base::OnceClosure swollen,
              bool down)
      : source_(source),
        copy_(copy),
        body_(body),
        radius_(radius),
        what_(what),
        color_callback_(std::move(color)),
        swollen_(std::move(swollen)),
        source_width_(source->width()),
        down_(down) {
    source_observation_.Observe(source);
    copy_observation_.Observe(copy);
    record_ = RecordContents(source, down);
    parent_ = source->GetWidget() ? source->GetWidget()->GetLayer() : nullptr;
    if (!parent_) {
      Finish();
      return;
    }
    parent_->AddObserver(this);
    layer_ = ::ui::Layer::Create(::ui::LAYER_TEXTURED);
    layer_->SetFillsBoundsOpaquely(false);
    layer_->set_delegate(this);
    parent_->Add(layer_.get());
    PlaceLayer();
    // Ended by its own clock, see AnimationProgressed().
    animation_.SetDuration(base::Seconds(10));
    last_ = base::TimeTicks::Now();
    animation_.Start();
  }

  PieceEffect(const PieceEffect&) = delete;
  PieceEffect& operator=(const PieceEffect&) = delete;
  ~PieceEffect() override = default;

 private:
  static float Smooth(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3 - 2 * x);
  }
  static float Mix(float a, float b, float t) { return a + (b - a) * t; }

  // The icon, title and button of the tab (not its background: it is no
  // longer drawn as the active tab).
  static cc::PaintRecord RecordContents(views::View* view, bool fading) {
    auto list = base::MakeRefCounted<cc::DisplayItemList>();
    ::ui::PaintContext context(list.get(), 1.0f, gfx::Rect(view->size()),
                               /*is_pixel_canvas=*/false);
    const views::PaintInfo info =
        views::PaintInfo::CreateRootPaintInfo(context, view->size());
    for (views::View* child : view->children()) {
      if (child->GetVisible() && !child->layer()) {
        child->Paint(info);
      }
    }
    if (fading) {
      PaintFadingChildren(view, context);
    }
    list->Finalize();
    return list->paint_op_buffer().DeepCopyAsRecord();
  }

  // On top of the window, over the tab and the slot of its copy.
  void PlaceLayer() {
    if (!source_ || !parent_) {
      return;
    }
    gfx::Rect tab = source_->ConvertRectToWidget(source_->GetLocalBounds());
    if (down_) {
      // Room on the sides too, for the blur.
      tab.Inset(gfx::Insets::TLBR(0, -kSide, -(tab.height() + 80), -kSide));
    } else {
      tab.set_width(source_width_ * 2 + 80);
    }
    layer_->SetBounds(tab);
    parent_->StackAtTop(layer_.get());
  }

  void Finish() {
    if (finished_) {
      return;
    }
    finished_ = true;
    animation_.set_delegate(nullptr);
    animation_.Stop();
    if (parent_) {
      parent_->RemoveObserver(this);
      if (layer_) {
        parent_->Remove(layer_.get());
      }
      parent_ = nullptr;
    }
    source_observation_.Reset();
    copy_observation_.Reset();
    copy_ = nullptr;
    swollen_.Reset();
    source_ = nullptr;
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE,
                                                              this);
  }

  // ::ui::LayerDelegate:
  void OnPaintLayer(const ::ui::PaintContext& context) override {
    ::ui::PaintRecorder recorder(context, layer_->size());
    if (!source_ || !copy_) {
      return;
    }
    gfx::Canvas* canvas = recorder.canvas();
    gfx::ScopedCanvas side(canvas);
    if (down_) {
      canvas->Translate(gfx::Vector2d(kSide, 0));
    }
    const SkColor color = color_callback_.Run();
    const float ms = ms_;
    // The piece goes along x in the strip, along y in a column: `h` is the
    // size of the tab across, `ex` where it ends, `cy` its middle across.
    const float h = down_ ? body_.width() : body_.height();
    // The tab narrows while the slot opens, when the strip is full.
    const float ex = down_ ? body_.bottom()
                           : body_.right() + source_->width() - source_width_;
    const float cy =
        down_ ? body_.CenterPoint().x() : body_.CenterPoint().y();
    const auto shape = [&](float along, float across, float length,
                           float thickness) {
      return down_ ? gfx::RectF(across, along, thickness, length)
                   : gfx::RectF(along, across, length, thickness);
    };

    // The tab as it was, until the piece has swollen; then it fades (250 ms).
    // One that was not the active tab lights up first.
    const float lit =
        (what_ == Duplicated::kActiveTab ? 1.0f : Smooth(ms / 110)) *
        (1 - Smooth((ms - kSwell) / 250));
    if (lit > 0) {
      gfx::ScopedCanvas scoped(canvas);
      const gfx::RectF tab =
          down_ ? body_
                : gfx::RectF(body_.x(), body_.y(), ex - body_.x(), h);
      canvas->ClipRect(tab);
      canvas->SaveLayerAlpha(static_cast<uint8_t>(255 * lit));
      cc::PaintFlags tab_flags;
      tab_flags.setAntiAlias(true);
      tab_flags.setColor(color);
      canvas->DrawRoundRect(tab, radius_, tab_flags);
      canvas->sk_canvas()->drawPicture(record_);
      canvas->Restore();
    }

    // The piece: where it is, how thick its neck still is (`pinch`).
    float lobe_x, lobe_w, lobe_h, pinch;
    float blur = 0, opacity = 1;
    if (ms < kSwell) {
      const float q = ms / kSwell * 0.7f;
      const float grown = Smooth(q / 0.6f);
      pinch = 1 - Smooth((q - 0.45f) / 0.55f);
      lobe_w = 12 + 16 * grown;
      lobe_h = h * (0.5f + 0.25f * grown);
      lobe_x = ex - 8 + 16 * grown;
    } else {
      const float q = (ms - kSwell) / kSlide;
      const float e = 1 - std::pow(1 - q, 3.0f);
      const float margin = down_ ? body_.y() : body_.x();
      const float slot_x = (down_ ? copy_->y() - source_->y()
                                  : copy_->x() - source_->x()) +
                           margin;
      const float slot_w = std::max(
          28.0f, down_ ? body_.height() : copy_->width() - 2 * margin);
      lobe_w = Mix(28, slot_w, e);
      lobe_h = Mix(h * 0.75f, h, e);
      lobe_x = Mix(ex + 8, slot_x, e);
      pinch = (1 - Smooth((0.7f - 0.45f) / 0.55f)) * (1 - Smooth(q / 0.3f));
      blur = 10 * Smooth(q / 0.6f);
      opacity = 1 - Smooth((q - 0.35f) / 0.65f);
    }
    if (opacity <= 0) {
      return;
    }
    // Blur, then keep only what is dense enough: the shapes flow together.
    static constexpr float kThreshold[20] = {1, 0, 0, 0, 0,   //
                                             0, 1, 0, 0, 0,   //
                                             0, 0, 1, 0, 0,   //
                                             0, 0, 0, 22, -9};
    sk_sp<cc::PaintFilter> filter = sk_make_sp<cc::ColorFilterPaintFilter>(
        cc::ColorFilter::MakeMatrix(kThreshold),
        sk_make_sp<cc::BlurPaintFilter>(4.5f, 4.5f, SkTileMode::kDecal,
                                        nullptr));
    if (blur > 0.1f) {
      filter = sk_make_sp<cc::BlurPaintFilter>(blur, blur, SkTileMode::kDecal,
                                               std::move(filter));
    }
    gfx::ScopedCanvas below(canvas);
    if (down_) {
      // The icon of the tab is above where the piece comes off.
      canvas->ClipRect(gfx::RectF(-kSide, ex - 6, layer_->size().width(),
                                  layer_->size().height()));
    }
    cc::PaintFlags goo;
    goo.setImageFilter(std::move(filter));
    goo.setAlphaf(opacity);
    canvas->sk_canvas()->saveLayer(goo);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(SkColorSetA(color, SK_AlphaOPAQUE));
    const float anchor_h = (h - 8) * (0.35f + 0.65f * pinch);
    canvas->DrawRoundRect(
        shape(ex - 16, cy - anchor_h / 2, 14 * pinch + 2, anchor_h), 6, flags);
    canvas->DrawRoundRect(shape(lobe_x, cy - lobe_h / 2, lobe_w, lobe_h),
                          std::max(radius_, 9.0f), flags);
    for (int i = 1; i <= 3; ++i) {
      const float k = i / 4.0f;
      const float r = (4.5f + 6 * std::abs(k - 0.5f)) * pinch;
      if (r > 0) {
        const float along = Mix(ex - 2, lobe_x, k);
        canvas->DrawCircle(
            down_ ? gfx::PointF(cy, along) : gfx::PointF(along, cy), r, flags);
      }
    }
    canvas->sk_canvas()->restore();
  }
  void OnDeviceScaleFactorChanged(float old_device_scale_factor,
                                  float new_device_scale_factor) override {}

  // ::ui::LayerObserver:
  void LayerDestroyed(::ui::Layer* layer) override {
    parent_ = nullptr;
    Finish();
  }

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override {
    // Creating the copy keeps the browser busy for a moment: a slow frame
    // does not skip a part of the movement.
    const base::TimeTicks now = base::TimeTicks::Now();
    ms_ += static_cast<float>(
        std::min(20.0, (now - last_).InMillisecondsF()));
    last_ = now;
    if (ms_ >= kSwell && swollen_) {
      std::move(swollen_).Run();
    }
    if (finished_) {
      return;
    }
    if (ms_ >= kSwell + kSlide) {
      Finish();
      return;
    }
    PlaceLayer();
    layer_->SchedulePaint(gfx::Rect(layer_->size()));
  }
  void AnimationEnded(const gfx::Animation* animation) override { Finish(); }

  // Either tab goes away: so does the piece.
  class Watcher : public views::ViewObserver {
   public:
    explicit Watcher(PieceEffect* effect) : effect_(effect) {}
    void OnViewIsDeleting(views::View* view) override {
      if (effect_->source_ == view) {
        effect_->source_ = nullptr;
      }
      effect_->Finish();
    }

   private:
    const raw_ptr<PieceEffect> effect_;
  };

  raw_ptr<views::View> source_;
  raw_ptr<views::View> copy_;
  const gfx::RectF body_;
  const float radius_;
  const Duplicated what_;
  const base::RepeatingCallback<SkColor()> color_callback_;
  base::OnceClosure swollen_;
  const int source_width_;
  const bool down_;
  float ms_ = 0;
  base::TimeTicks last_;
  cc::PaintRecord record_;
  bool finished_ = false;
  std::unique_ptr<::ui::Layer> layer_;
  raw_ptr<::ui::Layer> parent_ = nullptr;
  gfx::LinearAnimation animation_{this};
  Watcher watcher_{this};
  base::ScopedObservation<views::View, views::ViewObserver>
      source_observation_{&watcher_};
  base::ScopedObservation<views::View, views::ViewObserver>
      copy_observation_{&watcher_};
};

// A picture of a tab goes from where it was to its new place, that it hands
// over to.
class FlightEffect : public ::ui::LayerDelegate,
                     public ::ui::LayerObserver,
                     public views::ViewObserver,
                     public gfx::AnimationDelegate {
 public:
  explicit FlightEffect(views::View* from) {
    parent_ = from->GetWidget()->GetLayer();
    parent_->AddObserver(this);
    start_ = from->ConvertRectToWidget(from->GetLocalBounds());
    Flatten(from);
    // Before the picture: without a layer it would be painted at its place in
    // the column, outside of it.
    if (!from->layer()) {
      from->SetPaintToLayer();
      from->layer()->SetFillsBoundsOpaquely(false);
    }
    auto list = base::MakeRefCounted<cc::DisplayItemList>();
    ::ui::PaintContext context(list.get(), 1.0f, gfx::Rect(from->size()),
                               /*is_pixel_canvas=*/false);
    from->Paint(views::PaintInfo::CreateRootPaintInfo(context, from->size()));
    list->Finalize();
    record_ = list->paint_op_buffer().DeepCopyAsRecord();
    from->layer()->SetOpacity(0);
    from->SetProperty(kDissolved, true);
    layer_ = ::ui::Layer::Create(::ui::LAYER_TEXTURED);
    layer_->SetFillsBoundsOpaquely(false);
    layer_->set_delegate(this);
    layer_->SetBounds(start_);
    parent_->Add(layer_.get());
    parent_->StackAtTop(layer_.get());
    layer_->SchedulePaint(gfx::Rect(layer_->size()));
  }
  FlightEffect(const FlightEffect&) = delete;
  FlightEffect& operator=(const FlightEffect&) = delete;
  ~FlightEffect() override {
    if (parent_) {
      parent_->RemoveObserver(this);
      parent_->Remove(layer_.get());
    }
  }

  static void Land(std::unique_ptr<FlightEffect> flight, views::View* to) {
    if (!to || !flight->parent_) {
      return;
    }
    // Owns itself from here; see Finish().
    FlightEffect* const self = flight.release();
    self->to_ = to;
    self->observation_.Observe(to);
    self->animation_.SetDuration(base::Milliseconds(260));
    motion::StepPerFrame(self->animation_, to->GetWidget());
    self->animation_.Start();
  }

 private:
  void Finish() {
    if (finished_) {
      return;
    }
    finished_ = true;
    animation_.set_delegate(nullptr);
    animation_.Stop();
    observation_.Reset();
    to_ = nullptr;
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE,
                                                              this);
  }

  // ::ui::LayerDelegate:
  void OnPaintLayer(const ::ui::PaintContext& context) override {
    ::ui::PaintRecorder recorder(context, layer_->size());
    recorder.canvas()->sk_canvas()->drawPicture(record_);
  }
  void OnDeviceScaleFactorChanged(float old_device_scale_factor,
                                  float new_device_scale_factor) override {}

  // ::ui::LayerObserver:
  void LayerDestroyed(::ui::Layer* layer) override {
    parent_ = nullptr;
    if (to_) {
      Finish();
    }
  }

  // views::ViewObserver:
  void OnViewIsDeleting(views::View* view) override { Finish(); }

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override {
    const double t = animation->GetCurrentValue();
    const gfx::Rect end = to_->ConvertRectToWidget(to_->GetLocalBounds());
    const double e = gfx::Tween::CalculateValue(motion::kSoftTween, t);
    // Its size stays: the slot where it lands is still opening.
    layer_->SetBounds(gfx::Tween::RectValueBetween(
        e, start_, gfx::Rect(end.origin(), start_.size())));
    layer_->SetOpacity(
        static_cast<float>(1 - std::clamp((t - 0.45) / 0.55, 0.0, 1.0)));
    parent_->StackAtTop(layer_.get());
  }
  void AnimationEnded(const gfx::Animation* animation) override { Finish(); }

  gfx::Rect start_;
  cc::PaintRecord record_;
  std::unique_ptr<::ui::Layer> layer_;
  raw_ptr<::ui::Layer> parent_ = nullptr;
  raw_ptr<views::View> to_ = nullptr;
  bool finished_ = false;
  gfx::LinearAnimation animation_{this};
  base::ScopedObservation<views::View, views::ViewObserver> observation_{this};
};

Duplicated g_duplicating = Duplicated::kNone;

}  // namespace

base::OnceCallback<void(views::View*)> PickUp(views::View* view) {
  StopLiquidTo(view);
  if (!view || !motion::ShouldAnimate() || !view->GetWidget() ||
      !view->GetWidget()->IsVisible() || view->GetVisibleBounds().IsEmpty()) {
    return {};
  }
  // One that is still opening is taken as it will be.
  TabEffect::Start(view, TabEffect::Kind::kNone);
  return base::BindOnce(&FlightEffect::Land,
                        std::make_unique<FlightEffect>(view));
}

void PaintFadingChildren(views::View* view, const ::ui::PaintContext& context) {
  for (views::View* child : view->children()) {
    if (!child->GetVisible() || !child->layer() || child->size().IsEmpty() ||
        (views::IsViewClass<views::Button>(child) &&
         !child->GetCanProcessEventsWithinSubtree())) {
      continue;
    }
    ::ui::TransformRecorder at(context);
    at.Transform(gfx::Transform::MakeTranslation(child->x(), child->y()));
    child->Paint(views::PaintInfo::CreateRootPaintInfo(context, child->size()));
  }
}

void Vanish(views::View* view) {
  StopLiquidTo(view);
  if (!view) {
    return;
  }
  if (!view->layer()) {
    view->SetPaintToLayer();
    view->layer()->SetFillsBoundsOpaquely(false);
  }
  view->layer()->SetOpacity(0);
  view->SetProperty(kDissolved, true);
}

bool OwnsLayer(views::View* view, bool leave) {
  if (!view) {
    return false;
  }
  if (view->GetProperty(kDissolved)) {
    return true;
  }
  if (auto it = LiftEffect::Lifted().find(view);
      it != LiftEffect::Lifted().end()) {
    if (leave) {
      it->second->LeaveLayer();
    }
    return true;
  }
  return TabEffect::Owns(view, leave);
}

void SetDuplicating(Duplicated what) {
  g_duplicating = what;
}

Duplicated TakeDuplicating() {
  return std::exchange(g_duplicating, Duplicated::kNone);
}

bool SplitOff(views::View* source,
              views::View* copy,
              const gfx::RectF& body,
              float radius,
              Duplicated what,
              base::RepeatingCallback<SkColor()> color,
              base::OnceClosure swollen,
              bool down) {
  StopLiquidTo(source);
  if (!source || !copy || !source->GetWidget() || !motion::ShouldAnimate()) {
    return false;
  }
  // Owns itself; see Finish().
  new PieceEffect(source, copy, body, radius, what, std::move(color),
                  std::move(swollen), down);
  return true;
}

void Lift(views::View* view, bool lifted) {
  if (!view) {
    return;
  }
  if (lifted) {
    StopLiquidTo(view);
  }
  auto it = LiftEffect::Lifted().find(view);
  if (!lifted) {
    if (it != LiftEffect::Lifted().end()) {
      it->second->Drop();
    }
    return;
  }
  if (it != LiftEffect::Lifted().end() || !motion::ShouldAnimate()) {
    return;
  }
  // Owns itself; see Drop() and Finish().
  new LiftEffect(view);
}

void LiftCarried(views::View* view, bool lifted) {
  if (lifted) {
    StopLiquidTo(view);
  }
  auto it = LiftEffect::Lifted().find(view);
  if (it != LiftEffect::Lifted().end()) {
    if (lifted) {
      it->second->LiftAgain();
    } else {
      it->second->Drop();
    }
  } else if (view && lifted && motion::ShouldAnimate()) {
    // Grabbed while it opens: it is there at once.
    TabEffect::Start(view, TabEffect::Kind::kNone);
    // Owns itself; see Drop() and Finish().
    new LiftEffect(view, /*carried=*/true);
  }
}

void MoveCarried(views::View* view,
                 const gfx::Transform& where,
                 const gfx::RectF& body) {
  auto it = LiftEffect::Lifted().find(view);
  if (it != LiftEffect::Lifted().end()) {
    it->second->MoveTo(where, body);
  } else {
    view->SetTransform(where);
  }
}

void HideLifted(views::View* view, bool hidden) {
  if (view && view->layer()) {
    view->layer()->SetOpacity(hidden ? 0 : 1);
  }
  auto it = LiftEffect::Lifted().find(view);
  if (it != LiftEffect::Lifted().end()) {
    it->second->Hide(hidden);
  }
}

namespace {
std::map<const views::View*, base::TimeTicks>& JustOpened() {
  static base::NoDestructor<std::map<const views::View*, base::TimeTicks>>
      opened;
  return *opened;
}
}  // namespace

bool WasJustOpened(const views::View* view) {
  auto it = JustOpened().find(view);
  if (it == JustOpened().end()) {
    return false;
  }
  const bool recent = base::TimeTicks::Now() - it->second < base::Seconds(1);
  JustOpened().erase(it);
  return recent;
}

void FocusIn(views::View* view, base::TimeDelta delay) {
  if (view && motion::ShouldAnimate()) {
    std::erase_if(JustOpened(), [](const auto& entry) {
      return base::TimeTicks::Now() - entry.second > base::Seconds(1);
    });
    JustOpened()[view] = base::TimeTicks::Now();
  }
  TabEffect::Start(view, TabEffect::Kind::kFocusIn, delay);
}

void Dissolve(views::View* view, Place place) {
  StopLiquidTo(view);
  // A tab closed while it opens: the opening stops where it is.
  TabEffect::Start(view, TabEffect::Kind::kNone);
  DustBurst::Start(view, place);
}

}  // namespace elvind::tabs

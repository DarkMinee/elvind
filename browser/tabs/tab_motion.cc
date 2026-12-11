// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/tabs/tab_motion.h"

#include <algorithm>
#include <map>
#include <memory>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/task/sequenced_task_runner.h"
#include "base/scoped_observation.h"
#include "base/time/time.h"
#include "elvind/motion/motion.h"
#include "elvind/motion/motion_tokens.h"
#include "base/rand_util.h"
#include "cc/paint/paint_flags.h"
#include "base/functional/bind.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/layer_animator.h"
#include "ui/compositor/layer_solid_color.h"
#include "ui/gfx/geometry/rounded_corners_f.h"
#include "ui/compositor/layer_delegate.h"
#include "ui/compositor/layer_observer.h"
#include "ui/compositor/paint_recorder.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/linear_animation.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/geometry/linear_gradient.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/views/animation/animation_builder.h"
#include "ui/views/view.h"
#include "ui/views/view_observer.h"

namespace elvind::tabs {

namespace {

// The dust of a closing tab: grains of its colours, each released when the
// eroded edge reaches it and blown to the right. A layer of its own, next to
// the tab's, so that it outlives the tab.
class DustBurst : public ::ui::LayerDelegate,
                  public ::ui::LayerObserver,
                  public gfx::AnimationDelegate {
 public:
  static constexpr int kGrains = 420;
  static constexpr base::TimeDelta kDuration = base::Milliseconds(720);
  // The tab's erosion lasts 240 ms of the 720.
  static constexpr double kErosionShare = 240.0 / 720.0;

  static void Start(::ui::Layer* tab_layer,
                    SkColor background,
                    SkColor foreground) {
    if (!tab_layer || !tab_layer->parent() || tab_layer->bounds().IsEmpty()) {
      return;
    }
    new DustBurst(tab_layer, background, foreground);
  }

  DustBurst(const DustBurst&) = delete;
  DustBurst& operator=(const DustBurst&) = delete;
  ~DustBurst() override {
    if (parent_) {
      parent_->RemoveObserver(this);
      parent_->Remove(layer_.get());
    }
  }

 private:
  struct Grain {
    float x, y;    // In the tab, at the start.
    float release;  // When it leaves, 0 to 1 of the effect.
    float vx, vy;   // DIP per second.
    float size;
    SkColor color;
  };

  DustBurst(::ui::Layer* tab_layer, SkColor background, SkColor foreground)
      : layer_(::ui::Layer::Create(::ui::LAYER_TEXTURED)), animation_(this) {
    const gfx::Rect tab = tab_layer->bounds();
    // Room for the grains to fly to the right.
    constexpr int kReach = 170;
    layer_->SetBounds(gfx::Rect(tab.x(), tab.y() - 8, tab.width() + kReach,
                               tab.height() + 16));
    layer_->SetFillsBoundsOpaquely(false);
    layer_->set_delegate(this);
    parent_ = tab_layer->parent();
    parent_->Add(layer_.get());
    parent_->StackAbove(layer_.get(), tab_layer);
    parent_->AddObserver(this);

    grains_.reserve(kGrains);
    for (int i = 0; i < kGrains; ++i) {
      Grain grain;
      grain.x = static_cast<float>(base::RandDouble() * tab.width());
      grain.y = static_cast<float>(8 + base::RandDouble() * tab.height());
      // The edge of the tab's erosion (see TabEffect) reaches fraction f at
      // t = (f + 0.15) / 1.3 of the erosion.
      const double f = grain.x / std::max(1, tab.width());
      grain.release = static_cast<float>((f + 0.15) / 1.3 * kErosionShare);
      grain.vx = static_cast<float>(160 + base::RandDouble() * 260);
      grain.vy = static_cast<float>((base::RandDouble() - 0.6) * 90);
      grain.size = static_cast<float>(1.6 + base::RandDouble() * 2.2);
      const double shade = base::RandDouble();
      // Its colours, with enough contrast to be seen over the tab strip:
      // the text colour, and the tab's background made lighter or darker.
      const SkColor contrast = color_utils::IsDark(background)
                                   ? SK_ColorWHITE
                                   : SK_ColorBLACK;
      grain.color = shade < 0.45
                        ? foreground
                        : color_utils::AlphaBlend(
                              contrast, background,
                              static_cast<float>(
                                  0.2 + 0.25 * base::RandDouble()));
      grains_.push_back(grain);
    }
    animation_.SetDuration(kDuration);
    animation_.Start();
  }

  // ::ui::LayerDelegate:
  void OnPaintLayer(const ::ui::PaintContext& context) override {
    ::ui::PaintRecorder recorder(context, layer_->size());
    gfx::Canvas* canvas = recorder.canvas();
    const double t = animation_.GetCurrentValue();
    const float seconds = static_cast<float>(t * kDuration.InSecondsF());
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    for (const Grain& grain : grains_) {
      const float since = seconds - grain.release *
                                        static_cast<float>(
                                            kDuration.InSecondsF());
      if (since <= 0) {
        continue;
      }
      // Life after release: 420 ms, fading.
      const float life = std::min(1.0f, since / 0.42f);
      if (life >= 1) {
        continue;
      }
      // Blown: fast at first, slowing down.
      const float ease = 1 - (1 - life) * (1 - life);
      const float x = grain.x + grain.vx * 0.42f * ease;
      const float y = grain.y + grain.vy * 0.42f * ease;
      flags.setColor(SkColorSetA(grain.color,
                                 static_cast<U8CPU>(255 * (1 - life))));
      canvas->DrawRect(gfx::RectF(x, y, grain.size, grain.size), flags);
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
    if (parent_) {
      parent_->RemoveObserver(this);
      parent_->Remove(layer_.get());
      parent_ = nullptr;
    }
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE,
                                                              this);
  }

  std::unique_ptr<::ui::Layer> layer_;
  raw_ptr<::ui::Layer> parent_ = nullptr;
  std::vector<Grain> grains_;
  gfx::LinearAnimation animation_;
};

// Lives while its effect runs, or until the view goes away.
class TabEffect : public gfx::AnimationDelegate, public views::ViewObserver {
 public:
  enum class Kind { kFocusIn, kDissolve };

  static void Start(views::View* view,
                    Kind kind,
                    SkColor background = SK_ColorTRANSPARENT,
                    SkColor foreground = SK_ColorTRANSPARENT) {
    if (!view || !motion::ShouldAnimate()) {
      return;
    }
    // A tab closed while it opens: the opening stops where it is.
    if (auto it = Running().find(view); it != Running().end()) {
      it->second->Finish();
    }
    auto* effect = new TabEffect(view, kind);
    if (kind == Kind::kDissolve && view->layer()) {
      DustBurst::Start(view->layer(), background, foreground);
    }
    (void)effect;
  }

  TabEffect(const TabEffect&) = delete;
  TabEffect& operator=(const TabEffect&) = delete;
  ~TabEffect() override = default;

 private:
  TabEffect(views::View* view, Kind kind)
      : view_(view), kind_(kind), animation_(this) {
    observation_.Observe(view);
    Running()[view] = this;
    had_layer_ = !!view->layer();
    if (!had_layer_) {
      view->SetPaintToLayer();
      view->layer()->SetFillsBoundsOpaquely(false);
    }
    animation_.SetDuration(kind == Kind::kFocusIn ? base::Milliseconds(400)
                                                  : base::Milliseconds(240));
    Apply(0);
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
      const double local = std::clamp((t * 400 - 40) / 360, 0.0, 1.0);
      const double e = gfx::Tween::CalculateValue(motion::kSoftTween, local);
      layer->SetOpacity(static_cast<float>(e));
      layer->SetLayerBlur(static_cast<float>(10 * (1 - e)));
      const float s = static_cast<float>(0.94 + 0.06 * e);
      gfx::Transform transform;
      transform.Translate(w / 2, h / 2);
      transform.Scale(s, s);
      transform.Translate(-w / 2, -h / 2);
      layer->SetTransform(transform);
    } else {
      const double e = gfx::Tween::CalculateValue(motion::kExitTween, t);
      // The eroded edge runs from before the left side to past the right.
      const float edge = static_cast<float>(-0.3 + 1.3 * t);
      gfx::LinearGradient gradient(0);
      const float a = std::clamp(edge, 0.0f, 1.0f);
      const float b = std::clamp(edge + 0.3f, 0.0f, 1.0f);
      if (a > 0) {
        gradient.AddStep(0, 0);
      }
      if (b > a) {
        gradient.AddStep(a, 0);
        gradient.AddStep(b, 255);
      }
      if (b < 1) {
        gradient.AddStep(1, 255);
      }
      layer->SetGradientMask(gradient);
      layer->SetLayerBlur(static_cast<float>(3 * e));
      gfx::Transform transform;
      transform.Translate(static_cast<float>(14 * e), 0);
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
  bool had_layer_ = false;
  bool finished_ = false;
  gfx::LinearAnimation animation_;
  base::ScopedObservation<views::View, views::ViewObserver> observation_{this};
};

// The lift of a dragged tab: a soft shadow under it and the tab 2 px up.
class LiftEffect : public views::ViewObserver {
 public:
  static std::map<views::View*, LiftEffect*>& Lifted() {
    static base::NoDestructor<std::map<views::View*, LiftEffect*>> lifted;
    return *lifted;
  }

  explicit LiftEffect(views::View* view)
      : view_(view),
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

  // Settles back, then goes away.
  void Drop() {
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
  void Finish() {
    if (finished_) {
      return;
    }
    finished_ = true;
    if (view_) {
      Lifted().erase(view_);
      views::View* view = view_;
      observation_.Reset();
      view_ = nullptr;
      view->RemoveLayerFromRegions(shadow_.get());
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
    shadow_->GetAnimator()->AbortAllAnimations();
  }

  raw_ptr<views::View> view_;
  std::unique_ptr<::ui::Layer> shadow_;
  bool had_layer_ = false;
  bool finished_ = false;
  base::ScopedObservation<views::View, views::ViewObserver> observation_{
      this};
};

}  // namespace

void Lift(views::View* view, bool lifted) {
  if (!view) {
    return;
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

void FocusIn(views::View* view) {
  TabEffect::Start(view, TabEffect::Kind::kFocusIn);
}

void Dissolve(views::View* view, SkColor background, SkColor foreground) {
  TabEffect::Start(view, TabEffect::Kind::kDissolve, background, foreground);
}

}  // namespace elvind::tabs

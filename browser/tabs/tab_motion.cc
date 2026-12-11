// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/tabs/tab_motion.h"

#include <algorithm>
#include <map>

#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/task/sequenced_task_runner.h"
#include "base/scoped_observation.h"
#include "base/time/time.h"
#include "elvind/motion/motion.h"
#include "elvind/motion/motion_tokens.h"
#include "ui/compositor/layer.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/linear_animation.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/geometry/linear_gradient.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/views/view.h"
#include "ui/views/view_observer.h"

namespace elvind::tabs {

namespace {

// Lives while its effect runs, or until the view goes away.
class TabEffect : public gfx::AnimationDelegate, public views::ViewObserver {
 public:
  enum class Kind { kFocusIn, kDissolve };

  static void Start(views::View* view, Kind kind) {
    if (!view || !motion::ShouldAnimate()) {
      return;
    }
    // A tab closed while it opens: the opening stops where it is.
    if (auto it = Running().find(view); it != Running().end()) {
      it->second->Finish();
    }
    new TabEffect(view, kind);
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
    ui::Layer* layer = view_->layer();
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
    if (ui::Layer* layer = view_->layer()) {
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

}  // namespace

void FocusIn(views::View* view) {
  TabEffect::Start(view, TabEffect::Kind::kFocusIn);
}

void Dissolve(views::View* view) {
  TabEffect::Start(view, TabEffect::Kind::kDissolve);
}

}  // namespace elvind::tabs

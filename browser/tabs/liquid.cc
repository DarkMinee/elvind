// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/tabs/liquid.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <utility>

#include "base/feature_list.h"
#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/scoped_multi_source_observation.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "cc/paint/paint_flags.h"
#include "elvind/motion/motion.h"
#include "elvind/motion/per_frame.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkPathBuilder.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/layer_delegate.h"
#include "ui/compositor/paint_recorder.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/linear_animation.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/cubic_bezier.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/views/view.h"
#include "ui/views/view_observer.h"

namespace elvind::tabs {

namespace {

// On by default. --disable-features=ElvindLiquidTab changes tab at once.
BASE_FEATURE(kElvindLiquidTab, base::FEATURE_ENABLED_BY_DEFAULT);

// The part that leads arrives in 520 ms: at 45% of its way it covers both tabs.
// The part that follows waits, and arrives in 760 ms.
constexpr float kMs = 760, kLead = 520 / kMs, kSpan = 0.45f, kWait = 0.3f;
// The thread between them breaks when they are this far.
constexpr float kThread = 26;

float Mix(float a, float b, float t) {
  return a + (b - a) * t;
}

gfx::RectF Mix(const gfx::RectF& a, const gfx::RectF& b, float t) {
  return gfx::RectF(Mix(a.x(), b.x(), t), Mix(a.y(), b.y(), t),
                    Mix(a.width(), b.width(), t),
                    Mix(a.height(), b.height(), t));
}

float Soft(float t) {
  return static_cast<float>(gfx::Tween::CalculateValue(
      motion::kSoftTween, std::clamp(t, 0.0f, 1.0f)));
}

gfx::RectF Turned(const gfx::RectF& r) {
  return gfx::RectF(r.y(), r.x(), r.height(), r.width());
}

// The outline of two drops on a row, `a` before `b`, that melt when near.
void AddMelted(SkPathBuilder& path,
               const gfx::RectF& a,
               const gfx::RectF& b,
               float radius) {
  const auto add = [&](const gfx::RectF& r) {
    const float round = std::min({radius, r.width() / 2, r.height() / 2});
    path.addRRect(SkRRect::MakeRectXY(gfx::RectFToSkRect(r), round, round));
  };
  const float gap = b.x() - a.right();
  if (gap <= -2 * radius) {
    // One inside the other, or far into it: one drop.
    gfx::RectF both = a;
    both.Union(b);
    add(both);
    return;
  }
  add(a);
  add(b);
  const float apart = (gap + 2 * radius) / (kThread + 2 * radius);
  if (apart >= 1) {
    return;
  }
  // The neck leaves the sides where their corners begin and thins halfway.
  const float x0 = a.right() - radius, x1 = b.x() + radius;
  const float xm = (x0 + x1) / 2;
  const float middle =
      (a.CenterPoint().y() + b.CenterPoint().y()) / 2;
  const float half = std::max(
      std::min(a.height(), b.height()) / 2 * (1 - apart) * (1 - apart), 0.6f);
  const float bend = (x1 - x0) / 4;
  path.moveTo(x0, a.y());
  path.cubicTo(x0 + bend, a.y(), xm - bend, middle - half, xm, middle - half);
  path.cubicTo(xm + bend, middle - half, x1 - bend, b.y(), x1, b.y());
  path.lineTo(x1, b.bottom());
  path.cubicTo(x1 - bend, b.bottom(), xm + bend, middle + half, xm,
               middle + half);
  path.cubicTo(xm - bend, middle + half, x0 + bend, a.bottom(), x0,
               a.bottom());
  path.close();
}

class Liquid : public gfx::AnimationDelegate,
               public ui::LayerDelegate,
               public views::ViewObserver {
 public:
  Liquid(views::View* host, bool on_layer) : host_(host), animation_(this) {
    observations_.AddObservation(host);
    if (on_layer) {
      layer_ = ui::Layer::Create(ui::LAYER_TEXTURED);
      layer_->SetFillsBoundsOpaquely(false);
      layer_->set_delegate(this);
      layer_->SetBounds(host->layer()->bounds());
      host->AddLayerToRegion(layer_.get(), views::LayerRegion::kBelow);
    }
  }
  Liquid(const Liquid&) = delete;
  Liquid& operator=(const Liquid&) = delete;
  ~Liquid() override = default;

  // The drops, one for each host. An entry goes away when its drop arrives.
  static std::map<const views::View*, std::unique_ptr<Liquid>>& All() {
    static base::NoDestructor<
        std::map<const views::View*, std::unique_ptr<Liquid>>>
        all;
    return *all;
  }

  const views::View* to() const { return to_; }

  void Pour(views::View* from, views::View* to, LiquidLook look) {
    look_ = std::move(look);
    again_ = to_ != nullptr;
    if (again_) {
      lead_from_ = lead_;
      rest_from_ = rest_;
      Leave();
    } else {
      lead_from_ = rest_from_ = lead_ = rest_ = FillOf(from);
    }
    to_ = to;
    observations_.AddObservation(to);
    animation_.Stop();
    animation_.SetDuration(base::Milliseconds(kMs));
    motion::StepPerFrame(animation_, host_->GetWidget());
    animation_.Start();
    Step(0);
  }

  void Paint(gfx::Canvas* canvas) {
    if (!to_) {
      return;
    }
    const bool down = Down();
    gfx::RectF a = down ? Turned(lead_) : lead_;
    gfx::RectF b = down ? Turned(rest_) : rest_;
    if (b.CenterPoint().x() < a.CenterPoint().x()) {
      std::swap(a, b);
    }
    SkPathBuilder outline(SkPathFillType::kWinding);
    AddMelted(outline, a, b, look_.radius);
    SkPath path = outline.detach();
    if (down) {
      SkMatrix turn;
      turn.setAll(0, 1, 0, 1, 0, 0, 0, 0, 1);
      path = path.makeTransform(turn);
    }
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(look_.color.Run());
    canvas->DrawPath(path, flags);
  }

  // The new tab paints its own fill again.
  void Finish() {
    Damage();
    if (to_) {
      const raw_ptr<views::View> to = to_;
      Leave();
      to->SchedulePaint();
    }
    Retire();
  }

 private:
  gfx::RectF FillOf(const views::View* tab) const {
    return views::View::ConvertRectToTarget(tab, host_.get(),
                                            look_.fill.Run(tab));
  }

  bool Down() const {
    const gfx::Vector2dF way = lead_from_.CenterPoint() - goal_.CenterPoint();
    return std::abs(way.y()) > std::abs(way.x());
  }

  // Goes away soon: the animation or the view that ends it still runs.
  void Retire() {
    animation_.set_delegate(nullptr);
    animation_.Stop();
    observations_.RemoveAllObservations();
    if (layer_) {
      if (host_) {
        host_->RemoveLayerFromRegions(layer_.get());
      }
      layer_.reset();
    }
    to_ = nullptr;
    host_ = nullptr;
    for (auto it = All().begin(); it != All().end(); ++it) {
      if (it->second.get() == this) {
        std::unique_ptr<Liquid> self = std::move(it->second);
        All().erase(it);
        base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
            FROM_HERE, std::move(self));
        return;
      }
    }
  }

  void Leave() {
    if (to_ && to_ != host_) {
      observations_.RemoveObservation(to_);
    }
    to_ = nullptr;
  }

  void Step(float t) {
    Damage();
    // The tab may still move, or change width.
    goal_ = FillOf(to_);
    static const gfx::CubicBezier kLeadCurve(.5, 0, .1, 1);
    const float lead =
        again_ ? Soft(t / kLead)
               : static_cast<float>(
                     kLeadCurve.Solve(std::min(t / kLead, 1.0f)));
    gfx::RectF span = lead_from_;
    span.Union(goal_);
    // Along the way it stretches; across it goes straight to the new size.
    const gfx::RectF across = Mix(lead_from_, goal_, lead);
    lead_ = lead < kSpan ? Mix(lead_from_, span, lead / kSpan)
                         : Mix(span, goal_, (lead - kSpan) / (1 - kSpan));
    if (Down()) {
      lead_.set_x(across.x());
      lead_.set_width(across.width());
    } else {
      lead_.set_y(across.y());
      lead_.set_height(across.height());
    }
    // A drop that was already moving does not wait.
    rest_ = Mix(rest_from_, goal_,
                Soft(again_ ? t : (t - kWait) / (1 - kWait)));
    Damage();
  }

  void Damage() {
    gfx::RectF both = lead_;
    both.Union(rest_);
    gfx::Rect rect = gfx::ToEnclosingRect(both);
    rect.Outset(1);
    if (layer_) {
      layer_->SchedulePaint(rect);
    } else {
      host_->SchedulePaintInRect(rect);
    }
  }

  bool Arrived() const {
    const auto near = [this](const gfx::RectF& r) {
      return std::abs(r.x() - goal_.x()) + std::abs(r.y() - goal_.y()) +
                 std::abs(r.right() - goal_.right()) +
                 std::abs(r.bottom() - goal_.bottom()) <
             0.1f;
    };
    return near(lead_) && near(rest_);
  }

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override {
    Step(static_cast<float>(animation->GetCurrentValue()));
    if (Arrived()) {
      Finish();
    }
  }
  void AnimationEnded(const gfx::Animation* animation) override { Finish(); }

  // ui::LayerDelegate:
  void OnPaintLayer(const ui::PaintContext& context) override {
    ui::PaintRecorder recorder(context, layer_->size());
    Paint(recorder.canvas());
  }
  void OnDeviceScaleFactorChanged(float old_device_scale_factor,
                                  float new_device_scale_factor) override {}

  // views::ViewObserver:
  void OnViewBoundsChanged(views::View* view) override {
    if (view == host_ && layer_) {
      layer_->SetBounds(host_->layer()->bounds());
    }
  }
  void OnViewVisibilityChanged(views::View* view,
                               views::View* starting_view,
                               bool visible) override {
    if (view == to_ && !visible) {
      Finish();
    }
  }
  void OnViewRemovedFromWidget(views::View* view) override { Finish(); }
  void OnViewIsDeleting(views::View* view) override {
    Retire();
  }

  raw_ptr<views::View> host_;
  raw_ptr<views::View> to_ = nullptr;
  LiquidLook look_;
  // It was already moving when it was sent to `to_`.
  bool again_ = false;
  // In the host: where each part starts, where it is and where both go.
  gfx::RectF lead_from_, rest_from_, lead_, rest_, goal_;
  std::unique_ptr<ui::Layer> layer_;
  base::ScopedMultiSourceObservation<views::View, views::ViewObserver>
      observations_{this};
  gfx::LinearAnimation animation_;
};

bool CanBeSeen(const views::View* tab) {
  return tab && tab->GetWidget() && tab->IsDrawn() &&
         !tab->GetVisibleBounds().IsEmpty();
}

}  // namespace

void PourLiquid(views::View* host,
                views::View* from,
                views::View* to,
                LiquidLook look,
                bool on_layer) {
  if (!host || from == to || !CanBeSeen(from) || !CanBeSeen(to) ||
      !motion::ShouldAnimate() ||
      !base::FeatureList::IsEnabled(kElvindLiquidTab)) {
    StopLiquid(host);
    return;
  }
  std::unique_ptr<Liquid>& liquid = Liquid::All()[host];
  if (!liquid) {
    liquid = std::make_unique<Liquid>(host, on_layer);
  }
  liquid->Pour(from, to, std::move(look));
}

void StopLiquid(views::View* host) {
  if (auto it = Liquid::All().find(host); it != Liquid::All().end()) {
    it->second->Finish();
  }
}

void StopLiquidTo(const views::View* tab) {
  for (auto& [host, liquid] : Liquid::All()) {
    if (liquid->to() == tab) {
      liquid->Finish();
      return;
    }
  }
}

bool IsLiquidComing(const views::View* tab) {
  return std::ranges::any_of(Liquid::All(), [tab](const auto& it) {
    return it.second->to() == tab;
  });
}

void PaintLiquid(const views::View* host, gfx::Canvas* canvas) {
  if (auto it = Liquid::All().find(host); it != Liquid::All().end()) {
    it->second->Paint(canvas);
  }
}

}  // namespace elvind::tabs

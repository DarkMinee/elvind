// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/tabs/tab_hang.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

#include "base/memory/raw_ptr.h"
#include "base/scoped_observation.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "cc/paint/color_filter.h"
#include "cc/paint/display_item_list.h"
#include "cc/paint/paint_filter.h"
#include "cc/paint/paint_flags.h"
#include "cc/paint/paint_record.h"
#include "elvind/motion/motion.h"
#include "elvind/tabs/tab_motion.h"
#include "ui/compositor/compositor.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/layer_delegate.h"
#include "ui/compositor/layer_observer.h"
#include "ui/compositor/paint_context.h"
#include "ui/compositor/paint_recorder.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/linear_animation.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/views/paint_info.h"
#include "ui/views/view.h"
#include "ui/views/view_observer.h"
#include "ui/views/widget/widget.h"
#include "ui/views/widget/widget_observer.h"
#include "ui/views/win/hwnd_util.h"

namespace elvind::tabs {

namespace {

// Room around the tab for the blur and the shadow.
constexpr int kMargin = 30;

float Mix(float a, float b, float t) {
  return a + (b - a) * t;
}

class HangEffect;
HangEffect* g_hang = nullptr;

// Drawn on top of the window (the strip would cut it), with a picture of the
// tab's icon, title and button; the tab itself is hidden meanwhile.
class HangEffect : public ui::LayerDelegate,
                   public ui::LayerObserver,
                   public views::ViewObserver,
                   public gfx::AnimationDelegate {
 public:
  HangEffect(views::View* tab,
             const gfx::RectF& body,
             float radius,
             Place place)
      : tab_(tab),
        body_(body),
        radius_(radius),
        size_(tab->size()),
        place_(place) {
    g_hang = this;
    tab_observation_.Observe(tab);
    auto list = base::MakeRefCounted<cc::DisplayItemList>();
    ui::PaintContext context(list.get(), 1.0f, gfx::Rect(size_),
                             /*is_pixel_canvas=*/false);
    const views::PaintInfo info =
        views::PaintInfo::CreateRootPaintInfo(context, size_);
    for (views::View* child : tab->children()) {
      if (child->GetVisible() && !child->layer()) {
        child->Paint(info);
      }
    }
    if (place != Place::kStrip) {
      PaintFadingChildren(tab, context);
    }
    list->Finalize();
    record_ = list->paint_op_buffer().DeepCopyAsRecord();

    parent_ = tab->GetWidget()->GetLayer();
    parent_->AddObserver(this);
    layer_ = ui::Layer::Create(ui::LAYER_TEXTURED);
    layer_->SetFillsBoundsOpaquely(false);
    layer_->set_delegate(this);
    parent_->Add(layer_.get());
    HideLifted(tab, true);
    last_ = base::TimeTicks::Now();
    animation_.SetDuration(base::Hours(1));
    animation_.Start();
  }
  HangEffect(const HangEffect&) = delete;
  HangEffect& operator=(const HangEffect&) = delete;
  ~HangEffect() override = default;

  views::View* tab() { return tab_; }

  void Update(SkColor color,
              float grab,
              float pull,
              float reach,
              float slack) {
    color_ = color;
    grab_ = std::clamp(grab, 0.0f, 1.0f);
    reach_ = std::max(reach, 10.0f);
    target_ = pull > slack ? std::min(pull, reach_) : 0;
    PlaceLayer();
  }

  void Release() { target_ = 0; }

  void Snap() {
    if (shown_ < reach_ * 0.4f) {
      // Moved out of the strip sideways, or too fast to see the drop.
      Finish();
      return;
    }
    if (place_ == Place::kStrip) {
      PlaceLayer();
    }
    // The column has already taken the tab from the pointer: the drop stays
    // where it was last seen.
    snapped_ = true;
    shown_ = std::max(shown_, reach_ * 0.98f);
    ms_ = 0;
    tab_observation_.Reset();
    tab_ = nullptr;
    g_hang = nullptr;
  }

 private:
  void PlaceLayer() {
    if (!tab_ || !parent_) {
      return;
    }
    gfx::Rect bounds = tab_->ConvertRectToWidget(tab_->GetLocalBounds());
    bounds.Outset(kMargin);
    if (place_ == Place::kStrip) {
      bounds.set_height(bounds.height() + base::ClampCeil(reach_) +
                        size_.height());
    } else {
      const int room = base::ClampCeil(reach_) + size_.width();
      bounds.set_width(bounds.width() + room);
      if (place_ == Place::kColumnOnRight) {
        bounds.set_x(bounds.x() - room);
      }
      left_room_ = place_ == Place::kColumnOnRight ? room : 0;
    }
    layer_->SetBounds(bounds);
    parent_->StackAtTop(layer_.get());
  }

  void Finish() {
    if (finished_) {
      return;
    }
    finished_ = true;
    if (g_hang == this) {
      g_hang = nullptr;
    }
    animation_.set_delegate(nullptr);
    animation_.Stop();
    if (tab_) {
      HideLifted(tab_, false);
    }
    tab_observation_.Reset();
    tab_ = nullptr;
    if (parent_) {
      parent_->RemoveObserver(this);
      parent_->Remove(layer_.get());
      parent_ = nullptr;
    }
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE,
                                                              this);
  }

  // ui::LayerDelegate:
  void OnPaintLayer(const ui::PaintContext& context) override {
    ui::PaintRecorder recorder(context, layer_->size());
    gfx::Canvas* canvas = recorder.canvas();
    gfx::ScopedCanvas scoped(canvas);
    canvas->Translate(gfx::Vector2d(kMargin + left_room_, kMargin));

    const float w = body_.width(), h = body_.height();
    const float q = std::min(shown_ / reach_, 1.0f);
    const float ox = std::clamp(grab_ * size_.width() - body_.x(), 0.0f, w);
    // What is left in the strip, around the point where it was grabbed.
    float sw = w * (1 - q * 0.62f), sh = h * (1 - q * 0.5f);
    const float px = body_.x() + ox;
    float sx = Mix(body_.x(),
                   std::clamp(px - sw / 2, body_.x(), body_.right() - sw), q);
    float sy = body_.y() + (h - sh) * 0.25f;
    const float neck_top = sy + sh - 2;
    // The drop.
    float dw = w * (1 - 0.18f * q), dh = h * (1 + 0.25f * q);
    float dx = body_.x() + ox * (1 - dw / w);
    float dy = body_.y() + shown_;
    // In a column the drop goes to the side, `way` the page is.
    const bool aside = place_ != Place::kStrip;
    const float way = place_ == Place::kColumnOnRight ? -1 : 1;
    const float cy = body_.CenterPoint().y();
    if (aside) {
      sy = cy - sh / 2;
      dx += way * shown_;
      dy = cy - dh / 2;
    }

    float drop_alpha = 1;
    if (snapped_) {
      const float t = std::min(ms_ / 160, 1.0f);
      const float e = 1 - std::pow(1 - t, 3.0f);
      if (aside) {
        // Drawn back to the side it was pulled from.
        const float held = way > 0 ? sx : sx + sw;
        sw *= 1 - e;
        sx = way > 0 ? held : held - sw;
        sh *= 1 - 0.6f * e;
        sy = cy - sh / 2;
      } else {
        sy -= sh * 0.3f * e;
        sh *= 1 - e;
        sx += sw * 0.3f * e;
        sw *= 1 - 0.6f * e;
      }
      drop_alpha = 1 - std::clamp((ms_ - 160) / 120, 0.0f, 1.0f);
    }

    static constexpr float kThreshold[20] = {1, 0, 0, 0, 0,   //
                                             0, 1, 0, 0, 0,   //
                                             0, 0, 1, 0, 0,   //
                                             0, 0, 0, 22, -9};
    sk_sp<cc::PaintFilter> filter = sk_make_sp<cc::ColorFilterPaintFilter>(
        cc::ColorFilter::MakeMatrix(kThreshold),
        sk_make_sp<cc::BlurPaintFilter>(5.0f, 5.0f, SkTileMode::kDecal,
                                        nullptr));
    filter = sk_make_sp<cc::DropShadowPaintFilter>(
        0.0f, 6.0f * q, 6.0f, 6.0f, SkColor4f{0, 0, 0, 0.55f * q},
        cc::DropShadowPaintFilter::ShadowMode::kDrawShadowAndForeground,
        std::move(filter));
    cc::PaintFlags goo;
    goo.setImageFilter(std::move(filter));
    goo.setAlphaf(drop_alpha);
    canvas->sk_canvas()->saveLayer(goo);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(SkColorSetA(color_, SK_AlphaOPAQUE));
    if (sh > 0.5f && sw > 0.5f) {
      canvas->DrawRoundRect(gfx::RectF(sx, sy, sw, sh),
                            std::min({radius_, sh / 2, sw / 2}), flags);
    }
    canvas->DrawRoundRect(gfx::RectF(dx, dy, dw, dh), radius_, flags);
    if (!snapped_ && q < 0.98f) {
      constexpr int kNeck = 9;
      for (int i = 1; i <= kNeck; ++i) {
        const float k = i / (kNeck + 1.0f);
        const float r = h * 0.5f * std::pow(1 - q, 0.55f) *
                            (1 - std::abs(k - 0.5f) * 0.9f) +
                        1.5f;
        const gfx::PointF at =
            aside ? gfx::PointF(way > 0 ? Mix(sx + sw - 2, dx + 3, k)
                                        : Mix(sx + 2, dx + dw - 3, k),
                                cy)
                  : gfx::PointF(px, Mix(neck_top, dy + 3, k));
        canvas->DrawCircle(at, r, flags);
      }
    }
    canvas->sk_canvas()->restore();

    if (drop_alpha > 0) {
      gfx::ScopedCanvas contents(canvas);
      canvas->ClipRect(gfx::RectF(dx, dy, dw, dh));
      if (drop_alpha < 1) {
        canvas->SaveLayerAlpha(static_cast<uint8_t>(255 * drop_alpha));
      }
      if (aside) {
        // A lone icon stays in the middle of the drop.
        canvas->sk_canvas()->translate(
            w < 60 ? dx + dw / 2 - body_.CenterPoint().x() : way * shown_, 0);
        if (w >= 60) {
          // The icon goes along with the edge of the drop, that would cut it.
          canvas->sk_canvas()->translate(
              std::max(0.0f, dx - body_.x() - way * shown_), 0);
        }
      } else {
        canvas->sk_canvas()->translate(0, shown_ + (dh - h) / 2);
      }
      canvas->sk_canvas()->drawPicture(record_);
      if (drop_alpha < 1) {
        canvas->Restore();
      }
    }
  }
  void OnDeviceScaleFactorChanged(float old_device_scale_factor,
                                  float new_device_scale_factor) override {}

  // ui::LayerObserver:
  void LayerDestroyed(ui::Layer* layer) override {
    parent_ = nullptr;
    Finish();
  }

  // views::ViewObserver:
  void OnViewBoundsChanged(views::View* view) override {
    // The column opens or closes under a tab just brought into it: the picture
    // no longer has its size, and with the pointer still nothing updates it.
    if (place_ != Place::kStrip && view->width() != size_.width()) {
      Finish();
    }
  }
  void OnViewIsDeleting(views::View* view) override {
    tab_observation_.Reset();
    tab_ = nullptr;
    Finish();
  }

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override {
    // Its own clock: a slow frame does not skip a part of the movement.
    const base::TimeTicks now = base::TimeTicks::Now();
    const float dt = static_cast<float>(
        std::min(20.0, (now - last_).InMillisecondsF()));
    last_ = now;
    if (snapped_) {
      ms_ += dt;
      if (ms_ >= 280) {
        Finish();
        return;
      }
    } else {
      // Follows the pointer closely; goes back more calmly.
      shown_ += (target_ - shown_) *
                (1 - std::exp(-dt / (target_ > 0 ? 22 : 60)));
      if (target_ == 0 && shown_ < 0.5f) {
        Finish();
        return;
      }
      PlaceLayer();
    }
    layer_->SchedulePaint(gfx::Rect(layer_->size()));
  }

  raw_ptr<views::View> tab_;
  const gfx::RectF body_;
  const float radius_;
  const gfx::Size size_;
  const Place place_;
  // How much of the layer is on the left of the tab, besides the margin.
  int left_room_ = 0;
  SkColor color_ = SK_ColorGRAY;
  float grab_ = 0.5f;
  float reach_ = 40;
  float target_ = 0;
  float shown_ = 0;
  bool snapped_ = false;
  float ms_ = 0;
  bool finished_ = false;
  base::TimeTicks last_;
  cc::PaintRecord record_;
  std::unique_ptr<ui::Layer> layer_;
  raw_ptr<ui::Layer> parent_ = nullptr;
  gfx::LinearAnimation animation_{this};
  base::ScopedObservation<views::View, views::ViewObserver> tab_observation_{
      this};
};

// The visible part of the window grows from the drop to the whole window.
class WindowGrowth : public views::WidgetObserver,
                     public gfx::AnimationDelegate {
 public:
  WindowGrowth(views::Widget* widget, const gfx::RectF& drop)
      : widget_(widget), drop_(drop) {
    observation_.Observe(widget);
    last_ = base::TimeTicks::Now();
    Apply(0);
    animation_.SetDuration(base::Hours(1));
    animation_.Start();
  }
  WindowGrowth(const WindowGrowth&) = delete;
  WindowGrowth& operator=(const WindowGrowth&) = delete;
  ~WindowGrowth() override = default;

 private:
  void Apply(float e) {
    const gfx::Size size = widget_->GetSize();
    const float scale =
        widget_->GetCompositor()->device_scale_factor();
    const int x = base::ClampFloor(Mix(drop_.x(), 0, e) * scale);
    const int y = base::ClampFloor(Mix(drop_.y(), 0, e) * scale);
    const int right =
        base::ClampCeil(Mix(drop_.right(), size.width(), e) * scale);
    const int bottom =
        base::ClampCeil(Mix(drop_.bottom(), size.height(), e) * scale);
    const int corner = base::ClampRound(Mix(18, 16, e) * scale);
    // The window owns the region from here.
    ::SetWindowRgn(views::HWNDForWidget(widget_),
                   ::CreateRoundRectRgn(x, y, right + 1, bottom + 1, corner,
                                        corner),
                   TRUE);
  }

  void Finish() {
    if (!widget_) {
      return;
    }
    ::SetWindowRgn(views::HWNDForWidget(widget_), nullptr, TRUE);
    Forget();
  }
  void Forget() {
    animation_.set_delegate(nullptr);
    animation_.Stop();
    observation_.Reset();
    widget_ = nullptr;
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE,
                                                              this);
  }

  // views::WidgetObserver:
  void OnWidgetDestroying(views::Widget* widget) override { Forget(); }

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override {
    const base::TimeTicks now = base::TimeTicks::Now();
    ms_ += static_cast<float>(
        std::min(20.0, (now - last_).InMillisecondsF()));
    last_ = now;
    const float t = ms_ / 420;
    if (t >= 1 || widget_->IsMaximized()) {
      Finish();
      return;
    }
    Apply(1 - std::pow(1 - t, 3.0f));
  }

  raw_ptr<views::Widget> widget_;
  const gfx::RectF drop_;
  float ms_ = 0;
  base::TimeTicks last_;
  gfx::LinearAnimation animation_{this};
  base::ScopedObservation<views::Widget, views::WidgetObserver> observation_{
      this};
};

}  // namespace

void Hang(views::View* tab,
          const gfx::RectF& body,
          float radius,
          SkColor color,
          float grab,
          float pull,
          float reach,
          Place place,
          float slack) {
  if (!g_hang || g_hang->tab() != tab) {
    if (pull <= slack || !tab || !tab->GetWidget() || body.IsEmpty() ||
        !motion::ShouldAnimate()) {
      return;
    }
    HangRelease();
    // Owns itself; see Finish().
    new HangEffect(tab, body, radius, place);
  }
  g_hang->Update(color, grab, pull, reach, slack);
}

void HangRelease() {
  if (g_hang) {
    g_hang->Release();
  }
}

void HangSnap() {
  if (g_hang) {
    g_hang->Snap();
  }
}

void OpenFromDrop(views::Widget* widget,
                  const gfx::Point& pointer,
                  const gfx::Point& grab,
                  const gfx::Size& tab) {
  if (!widget || !motion::ShouldAnimate() || widget->IsMaximized()) {
    return;
  }
  const float w = tab.width() * 0.82f, h = tab.height() * 1.25f;
  // Owns itself; see Forget().
  new WindowGrowth(widget,
                   gfx::RectF(pointer.x() - grab.x() * 0.82f,
                              pointer.y() - grab.y() * 1.25f, w, h));
}

}  // namespace elvind::tabs

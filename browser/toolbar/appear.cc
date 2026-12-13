// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/toolbar/appear.h"

#include <memory>
#include <optional>

#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "elvind/motion/motion.h"
#include "elvind/motion/motion_tokens.h"
#include "elvind/motion/per_frame.h"
#include "ui/base/class_property.h"
#include "ui/compositor/layer.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/slide_animation.h"
#include "ui/views/layout/flex_layout_types.h"
#include "ui/views/view.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/widget/widget.h"

namespace elvind::toolbar {

namespace {

class Appearance : public gfx::AnimationDelegate {
 public:
  explicit Appearance(views::View* view) : view_(view) {
    animation_.SetSlideDuration(motion::kMedium);
    animation_.SetTweenType(motion::kSoftTween);
    animation_.Reset(view->GetVisible() ? 1 : 0);
    shown_ = view->GetVisible();
  }
  Appearance(const Appearance&) = delete;
  Appearance& operator=(const Appearance&) = delete;
  ~Appearance() override = default;

  bool shown() const { return shown_; }

  void Set(bool shown) {
    shown_ = shown;
    if (!running_) {
      running_ = true;
      if (const auto* const flex = view_->GetProperty(views::kFlexBehaviorKey)) {
        flex_ = *flex;
      }
      view_->SetProperty(
          views::kFlexBehaviorKey,
          views::FlexSpecification(base::BindRepeating(
              [](const Appearance* appearance, const views::View* view,
                 const views::SizeBounds&) {
                const gfx::Size size = view->GetPreferredSize();
                // Never 0: the toolbar takes a button without room for one
                // that does not fit, and shows its overflow menu.
                return gfx::Size(
                    appearance->animation_.CurrentValueBetween(1, size.width()),
                    size.height());
              },
              base::Unretained(this))));
      if (!view_->layer()) {
        own_layer_ = true;
        view_->SetPaintToLayer();
        view_->layer()->SetFillsBoundsOpaquely(false);
      }
    }
    motion::StepPerFrame(animation_, view_->GetWidget());
    view_->layer()->SetOpacity(GetOpacity());
    view_->SetVisible(true);
    if (shown) {
      animation_.Show();
    } else {
      animation_.Hide();
    }
    Step();
  }

 private:
  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation*) override { Step(); }
  void AnimationEnded(const gfx::Animation*) override {
    running_ = false;
    if (flex_) {
      view_->SetProperty(views::kFlexBehaviorKey, *flex_);
      flex_.reset();
    } else {
      view_->ClearProperty(views::kFlexBehaviorKey);
    }
    view_->layer()->SetOpacity(1.f);
    if (own_layer_) {
      own_layer_ = false;
      view_->DestroyLayer();
    }
    view_->SetVisible(shown_);
    view_->InvalidateLayout();
  }

  // The room comes first, then what stands in it.
  float GetOpacity() const {
    const double value = animation_.GetCurrentValue();
    return static_cast<float>(value < 0.3 ? 0 : (value - 0.3) / 0.7);
  }

  void Step() {
    if (view_->layer()) {
      view_->layer()->SetOpacity(GetOpacity());
    }
    view_->InvalidateLayout();
  }

  const raw_ptr<views::View> view_;
  gfx::SlideAnimation animation_{this};
  bool shown_ = false;
  bool running_ = false;
  bool own_layer_ = false;
  std::optional<views::FlexSpecification> flex_;
};

}  // namespace

}  // namespace elvind::toolbar

DEFINE_UI_CLASS_PROPERTY_TYPE(elvind::toolbar::Appearance*)

namespace elvind::toolbar {

namespace {
DEFINE_OWNED_UI_CLASS_PROPERTY_KEY(Appearance, kAppearanceKey)
}  // namespace

void SetShown(views::View* view, bool shown) {
  Appearance* appearance = view->GetProperty(kAppearanceKey);
  if ((appearance ? appearance->shown() : view->GetVisible()) == shown) {
    return;
  }
  const views::Widget* const widget = view->GetWidget();
  if (!widget || !widget->IsVisible() || !motion::ShouldAnimate()) {
    view->ClearProperty(kAppearanceKey);
    view->SetVisible(shown);
    return;
  }
  if (!appearance) {
    appearance =
        view->SetProperty(kAppearanceKey, std::make_unique<Appearance>(view));
  }
  appearance->Set(shown);
}

}  // namespace elvind::toolbar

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
#include "ui/gfx/geometry/insets.h"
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
      // The space next to it comes and goes with it too: a hidden button
      // leaves one space between its neighbours, a shown one two. Its
      // internal padding eats into both, by half the space at most.
      own_padding_.reset();
      if (const auto* const padding =
              view_->GetProperty(views::kInternalPaddingKey)) {
        own_padding_ = *padding;
      }
      space_ = MeasureSpace();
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
    if (own_padding_) {
      view_->SetProperty(views::kInternalPaddingKey, *own_padding_);
    } else {
      view_->ClearProperty(views::kInternalPaddingKey);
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
    if (running_ && space_ > 0) {
      const int eaten = static_cast<int>(
          space_ / 2.0 * (1 - animation_.GetCurrentValue()) + 0.5);
      gfx::Insets padding = own_padding_.value_or(gfx::Insets());
      padding.set_left(std::max(padding.left(), eaten));
      padding.set_right(std::max(padding.right(), eaten));
      view_->SetProperty(views::kInternalPaddingKey, padding);
    }
    view_->InvalidateLayout();
  }

  const raw_ptr<views::View> view_;
  gfx::SlideAnimation animation_{this};
  bool shown_ = false;
  bool running_ = false;
  bool own_layer_ = false;
  std::optional<views::FlexSpecification> flex_;
  // Space between the visible neighbours of the view, measured as the animation
  // starts.
  int MeasureSpace() const {
    const views::View* const parent = view_->parent();
    if (!parent) {
      return 0;
    }
    const views::View* before = nullptr;
    const views::View* after = nullptr;
    bool past = false;
    for (const views::View* child : parent->children()) {
      if (child == view_) {
        past = true;
        continue;
      }
      if (!child->GetVisible() || child->bounds().IsEmpty()) {
        continue;
      }
      if (!past) {
        before = child;
      } else if (!after) {
        after = child;
      }
    }
    if (view_->GetVisible() && !view_->bounds().IsEmpty()) {
      if (before) {
        return std::max(0, view_->x() - before->bounds().right());
      }
      if (after) {
        return std::max(0, after->x() - view_->bounds().right());
      }
      return 0;
    }
    return before && after
               ? std::max(0, after->x() - before->bounds().right())
               : 0;
  }

  // The view's own internal padding, if any.
  std::optional<gfx::Insets> own_padding_;
  int space_ = 0;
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

// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/toolbar/appear.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <vector>

#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/numerics/safe_conversions.h"
#include "elvind/motion/motion.h"
#include "elvind/motion/motion_tokens.h"
#include "elvind/motion/per_frame.h"
#include "ui/base/class_property.h"
#include "ui/compositor/layer.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/slide_animation.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/views/layout/flex_layout_types.h"
#include "ui/views/layout/layout_manager_base.h"
#include "ui/views/layout/proposed_layout.h"
#include "ui/views/view.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/view_tracker.h"
#include "ui/views/widget/widget.h"

namespace elvind::toolbar {

namespace {

// A view, and what goes with it, on its way in or out. The room between its two
// neighbours goes straight from what the layout gives without it to what the
// layout gives with it: both are asked to the layout itself before the start, so
// that nothing jumps in the first frame or in the last one.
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
  ~Appearance() override { std::erase(Running(), this); }

  bool shown() const { return shown_; }
  void set_companion(views::View* companion) {
    companion_.SetView(companion);
    companion->SetVisible(view_->GetVisible());
  }

  // At once.
  void Jump(bool shown) {
    shown_ = shown;
    animation_.Reset(shown ? 1 : 0);
    End();
  }

  void Set(bool shown) {
    shown_ = shown;
    if (!running_) {
      Begin();
      if (!Measure()) {
        // No room for it, or not in a row that can tell.
        Jump(shown);
        return;
      }
    }
    motion::StepPerFrame(animation_, view_->GetWidget());
    if (shown) {
      animation_.Show();
    } else {
      animation_.Hide();
    }
    Step();
  }

  // How much of the room it takes when it is all there is not taken yet.
  int GetMissingRoom() const { return missing_; }

  // The padding that is there only to take room away.
  gfx::Insets GetAddedPadding() const {
    for (const Part& part : parts_) {
      if (part.view == view_) {
        return part.added;
      }
    }
    return gfx::Insets();
  }

 private:
  // A view that moves, and how it was before.
  struct Part {
    raw_ptr<views::View> view;
    std::optional<views::FlexSpecification> flex;
    gfx::Insets padding;
    gfx::Insets added;
    bool had_padding = false;
    bool own_layer = false;
    // Its width when it is all there, and now.
    int full_width = 0;
    int width = 0;
  };

  static std::vector<Appearance*>& Running() {
    static base::NoDestructor<std::vector<Appearance*>> running;
    return *running;
  }

  void Begin() {
    running_ = true;
    Running().push_back(this);
    parts_.clear();
    const views::View* const parent = view_->parent();
    for (views::View* child : parent->children()) {
      if (child != view_ && child != companion_.view()) {
        continue;
      }
      Part part;
      part.view = child;
      if (const auto* const flex = child->GetProperty(views::kFlexBehaviorKey)) {
        part.flex = *flex;
      }
      if (const auto* const padding =
              child->GetProperty(views::kInternalPaddingKey)) {
        part.padding = *padding;
        part.had_padding = true;
      }
      if (!child->layer()) {
        part.own_layer = true;
        child->SetPaintToLayer();
        child->layer()->SetFillsBoundsOpaquely(false);
      }
      child->layer()->SetOpacity(GetOpacity());
      child->SetVisible(true);
      parts_.push_back(std::move(part));
    }
  }

  // Lets the layout see the views as they are when nothing moves; `there` or
  // not.
  void Settle(bool there) {
    missing_ = 0;
    for (Part& part : parts_) {
      part.added = gfx::Insets();
      if (part.flex) {
        part.view->SetProperty(views::kFlexBehaviorKey, *part.flex);
      } else {
        part.view->ClearProperty(views::kFlexBehaviorKey);
      }
      if (part.had_padding) {
        part.view->SetProperty(views::kInternalPaddingKey, part.padding);
      } else {
        part.view->ClearProperty(views::kInternalPaddingKey);
      }
      part.view->SetProperty(views::kViewIgnoredByLayoutKey, !there);
    }
  }

  // The rooms around the views and their widths, with them and without them.
  // The others that are moving count as already arrived.
  bool Measure() {
    views::View* const parent = view_->parent();
    auto* const layout =
        static_cast<views::LayoutManagerBase*>(parent->GetLayoutManager());
    if (!layout || parts_.empty()) {
      return false;
    }
    std::vector<Appearance*> others;
    for (Appearance* other : Running()) {
      if (other != this && other->view_->parent() == parent) {
        other->Settle(other->shown_);
        others.push_back(other);
      }
    }
    Settle(true);
    parent->InvalidateLayout();
    const views::ProposedLayout with = layout->GetProposedLayout(parent->size());
    // The room after them may not be theirs to give: past a gap without width
    // it belongs to the next view.
    parts_.back().view->SetProperty(
        views::kInternalPaddingKey,
        gfx::Insets::TLBR(0, 0, 0, parent->width()));
    parent->InvalidateLayout();
    const views::ProposedLayout squeezed =
        layout->GetProposedLayout(parent->size());
    Settle(false);
    parent->InvalidateLayout();
    const views::ProposedLayout without =
        layout->GetProposedLayout(parent->size());
    Settle(true);
    for (Appearance* other : others) {
      other->Settle(true);
      other->Step();
    }
    parent->InvalidateLayout();

    // Null if it is not there.
    auto bounds_in = [](const views::ProposedLayout& in,
                        const views::View* view) -> const gfx::Rect* {
      const views::ChildLayout* const child = in.GetLayoutFor(view);
      return child && child->visible ? &child->bounds : nullptr;
    };
    const views::View* before = nullptr;
    const views::View* after = nullptr;
    bool past = false;
    for (const views::View* child : parent->children()) {
      if (std::ranges::any_of(
              parts_, [&](const Part& part) { return part.view == child; })) {
        past = true;
      } else if (bounds_in(with, child) && bounds_in(without, child)) {
        if (!past) {
          before = child;
        } else if (!after) {
          after = child;
        }
      }
    }
    full_.clear();
    int x = before ? bounds_in(with, before)->right() : 0;
    for (Part& part : parts_) {
      const gfx::Rect* const bounds = bounds_in(with, part.view);
      if (!bounds) {
        return false;
      }
      part.full_width = bounds->width();
      full_.push_back(bounds->x() - x);
      full_.push_back(bounds->width());
      x = bounds->right();
    }
    full_.push_back(after ? bounds_in(with, after)->x() - x : 0);
    const gfx::Rect* const last = bounds_in(squeezed, parts_.back().view);
    const gfx::Rect* const next = after ? bounds_in(squeezed, after) : nullptr;
    const int fixed = last && next ? next->x() - last->right() : 0;
    const int left_over =
        after ? bounds_in(without, after)->x() -
                    (before ? bounds_in(without, before)->right() : 0)
              : 0;

    // Without them, they stand in the middle of the room between the two, as
    // thin as they can be. Never 0: the toolbar takes a button without room for
    // one that does not fit, and shows its overflow menu.
    const int count = static_cast<int>(parts_.size());
    const int free = std::max(0, left_over - count);
    empty_.assign(full_.size(), 0);
    for (size_t i = 1; i < full_.size(); i += 2) {
      empty_[i] = 1;
    }
    empty_.back() = std::clamp(free - std::min(full_.front(), free / 2),
                               std::min(fixed, full_.back()), full_.back());
    empty_.front() = std::clamp(free - empty_.back(), 0, full_.front());
    return true;
  }

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation*) override { Step(); }
  void AnimationEnded(const gfx::Animation*) override { End(); }

  void End() {
    if (running_) {
      running_ = false;
      missing_ = 0;
      std::erase(Running(), this);
      Settle(true);
      for (Part& part : parts_) {
        part.view->ClearProperty(views::kViewIgnoredByLayoutKey);
        part.view->layer()->SetOpacity(1.f);
        if (part.own_layer) {
          part.view->DestroyLayer();
        }
      }
      parts_.clear();
    }
    if (views::View* const companion = companion_.view()) {
      companion->SetVisible(shown_);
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
    if (!running_) {
      return;
    }
    // The edges move and are rounded, not the sizes: the sum of these never
    // goes back.
    const double value = animation_.GetCurrentValue();
    std::vector<int> sizes;
    double from = 0;
    double to = 0;
    int edge = 0;
    for (size_t i = 0; i < full_.size(); ++i) {
      from += empty_[i];
      to += full_[i];
      const int next = base::ClampRound(from + (to - from) * value);
      sizes.push_back(next - edge);
      edge = next;
    }
    missing_ = base::ClampRound(to) - edge;
    for (size_t i = 0; i < parts_.size(); ++i) {
      Part& part = parts_[i];
      part.width = std::max(1, sizes[2 * i + 1]);
      // What a room lacks is taken from it as padding of the view.
      part.added.set_left(std::max(0, full_[2 * i] - sizes[2 * i]));
      if (i + 1 == parts_.size()) {
        part.added.set_right(std::max(0, full_.back() - sizes.back()));
      }
      part.view->SetProperty(views::kInternalPaddingKey,
                             part.padding + part.added);
      part.view->SetProperty(
          views::kFlexBehaviorKey,
          views::FlexSpecification(base::BindRepeating(
              [](int width, const views::View* view, const views::SizeBounds&) {
                return gfx::Size(width, view->GetPreferredSize().height());
              },
              part.width)));
      if (part.view->layer()) {
        part.view->layer()->SetOpacity(GetOpacity());
      }
      part.view->InvalidateLayout();
    }
  }

  const raw_ptr<views::View> view_;
  // Comes and goes with it: a separator.
  views::ViewTracker companion_;
  gfx::SlideAnimation animation_{this};
  bool shown_ = false;
  bool running_ = false;
  std::vector<Part> parts_;
  // Room, view, room, view... room: the sizes with the views and without.
  std::vector<int> full_;
  std::vector<int> empty_;
  int missing_ = 0;
};

}  // namespace

}  // namespace elvind::toolbar

DEFINE_UI_CLASS_PROPERTY_TYPE(elvind::toolbar::Appearance*)

namespace elvind::toolbar {

namespace {
DEFINE_OWNED_UI_CLASS_PROPERTY_KEY(Appearance, kAppearanceKey)

Appearance* GetOrMake(views::View* view) {
  Appearance* const appearance = view->GetProperty(kAppearanceKey);
  return appearance ? appearance
                    : view->SetProperty(kAppearanceKey,
                                        std::make_unique<Appearance>(view));
}
}  // namespace

void SetShown(views::View* view, bool shown) {
  Appearance* const appearance = view->GetProperty(kAppearanceKey);
  if ((appearance ? appearance->shown() : view->GetVisible()) == shown) {
    return;
  }
  const views::Widget* const widget = view->GetWidget();
  if (!widget || !widget->IsVisible() || !motion::ShouldAnimate()) {
    if (appearance) {
      appearance->Jump(shown);
    } else {
      view->SetVisible(shown);
    }
    return;
  }
  GetOrMake(view)->Set(shown);
}

void SetCompanion(views::View* view, views::View* companion) {
  GetOrMake(view)->set_companion(companion);
}

int GetMissingRoom(const views::View* view) {
  const Appearance* const appearance = view->GetProperty(kAppearanceKey);
  return appearance ? appearance->GetMissingRoom() : 0;
}

gfx::Insets GetAddedPadding(const views::View* view) {
  const Appearance* const appearance = view->GetProperty(kAppearanceKey);
  return appearance ? appearance->GetAddedPadding() : gfx::Insets();
}

}  // namespace elvind::toolbar

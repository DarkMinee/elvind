// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/tabs/layout_switch.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "base/feature_list.h"
#include "base/memory/ptr_util.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "cc/paint/display_item_list.h"
#include "cc/paint/paint_canvas.h"
#include "cc/paint/paint_record.h"
#include "elvind/motion/motion.h"
#include "elvind/motion/motion_tokens.h"
#include "elvind/motion/per_frame.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/layer_delegate.h"
#include "ui/compositor/paint_context.h"
#include "ui/compositor/paint_recorder.h"
#include "ui/compositor/transform_recorder.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/cubic_bezier.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/separator.h"
#include "ui/views/paint_info.h"
#include "ui/views/view.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"

namespace elvind::tabs {

namespace {

// Turn it off with --disable-features=ElvindTabLayoutSwitch.
BASE_FEATURE(kElvindTabLayoutSwitch, base::FEATURE_ENABLED_BY_DEFAULT);

// The timeline of the preview, in milliseconds.
constexpr double kFold = 190;
constexpr double kColumnOpens = 130;
constexpr double kColumnCloses = 60;
constexpr double kColumn = motion::kMedium.InMillisecondsF();
constexpr double kUnroll = motion::kMedium.InMillisecondsF();
constexpr double kStagger = motion::kStagger.InMillisecondsF();
// With many tabs they start closer to each other.
constexpr double kMaxStagger = 260;
constexpr double kLinesOut = motion::kQuick.InMillisecondsF();
constexpr double kLinesIn = 150;
// How far an item slides to its place, in DIP.
constexpr double kSlideDown = 16;
constexpr double kSlideAlong = 22;

double Clamp(double x) {
  return std::clamp(x, 0.0, 1.0);
}

double Ease(const motion::Curve& curve, double x) {
  return gfx::CubicBezier(curve.x1, curve.y1, curve.x2, curve.y2)
      .Solve(Clamp(x));
}

enum class Kind { kOther, kItem, kLine };

// The views of the strips are Chromium's, in targets that depend on this one:
// they are told apart by the name of their class.
Kind KindOf(const views::View* view) {
  const std::string_view name = view->GetClassName();
  if (name == "Tab" || name == "TabView" || name == "SplitTabView" ||
      name == "TabGroupHeader" || name == "TabGroupHeaderView" ||
      views::IsViewClass<views::Button>(view)) {
    return Kind::kItem;
  }
  if (name == "TabGroupUnderline" || name == "TabGroupLineView" ||
      views::IsViewClass<views::Separator>(view)) {
    return Kind::kLine;
  }
  return Kind::kOther;
}

// `view` is painted at the origin; what has a layer inside of it as well.
void PaintInside(views::View* view,
                 const gfx::Vector2d& offset,
                 const ::ui::PaintContext& context) {
  for (views::View* child : view->GetChildrenInZOrder()) {
    if (!child->GetVisible() || child->size().IsEmpty()) {
      continue;
    }
    const gfx::Vector2d at = offset + child->GetMirroredPosition().OffsetFromOrigin();
    if (child->layer()) {
      // As it will be: an icon that is still fading in counts.
      if (child->layer()->GetTargetOpacity() < 0.05f) {
        continue;
      }
      ::ui::TransformRecorder recorder(context);
      recorder.Transform(gfx::Transform::MakeTranslation(at.x(), at.y()));
      child->Paint(
          views::PaintInfo::CreateRootPaintInfo(context, child->size()));
    }
    PaintInside(child, at, context);
  }
}

cc::PaintRecord TakePicture(views::View* view) {
  // Large enough for everything to count as changed: nothing comes from an
  // earlier painting.
  constexpr gfx::Rect kAll(-16000, -16000, 32000, 32000);
  auto list = base::MakeRefCounted<cc::DisplayItemList>();
  ::ui::PaintContext context(list.get(), 1.0f, kAll,
                             /*is_pixel_canvas=*/false);
  {
    ::ui::TransformRecorder recorder(context);
    if (!view->layer()) {
      const gfx::Point at = view->GetMirroredPosition();
      recorder.Transform(gfx::Transform::MakeTranslation(-at.x(), -at.y()));
    }
    view->Paint(views::PaintInfo::CreateRootPaintInfo(
        context, view->layer() || !view->parent() ? view->size()
                                                  : view->parent()->size()));
  }
  PaintInside(view, gfx::Vector2d(), context);
  list->Finalize();
  // Its next painting starts anew too.
  view->SchedulePaint();
  return list->paint_op_buffer().DeepCopyAsRecord();
}

}  // namespace

// A picture in a layer of its own.
class LayoutSwitch::Piece : public ::ui::LayerDelegate {
 public:
  // `seen` is the part of `bounds` that can be seen, both in the window.
  Piece(::ui::Layer* stage,
        cc::PaintRecord record,
        const gfx::Rect& bounds,
        const gfx::Rect& seen)
      : place_(bounds),
        record_(std::move(record)),
        inside_(bounds.origin() - seen.origin()),
        layer_(::ui::Layer::Create(::ui::LAYER_TEXTURED)) {
    layer_->SetFillsBoundsOpaquely(false);
    layer_->set_delegate(this);
    layer_->SetBounds(seen);
    layer_->SetOpacity(0);
    stage->Add(layer_.get());
    layer_->SchedulePaint(gfx::Rect(layer_->size()));
  }
  Piece(const Piece&) = delete;
  Piece& operator=(const Piece&) = delete;
  ~Piece() override { layer_->set_delegate(nullptr); }

  void Show(double x, double y, double opacity) {
    layer_->SetTransform(gfx::Transform::MakeTranslation(
        static_cast<float>(x), static_cast<float>(y)));
    layer_->SetOpacity(static_cast<float>(Clamp(opacity)));
  }
  const gfx::Rect& place() const { return place_; }

 private:
  // ::ui::LayerDelegate:
  void OnPaintLayer(const ::ui::PaintContext& context) override {
    ::ui::PaintRecorder recorder(context, layer_->size());
    recorder.canvas()->Translate(inside_);
    recorder.canvas()->sk_canvas()->drawPicture(record_);
  }
  void OnDeviceScaleFactorChanged(float old_device_scale_factor,
                                  float new_device_scale_factor) override {}

  const gfx::Rect place_;
  const cc::PaintRecord record_;
  const gfx::Vector2d inside_;
  std::unique_ptr<::ui::Layer> layer_;
};

LayoutSwitch::Side::Side() = default;
LayoutSwitch::Side::~Side() = default;

// static
std::unique_ptr<LayoutSwitch> LayoutSwitch::Start(views::View* from,
                                                  bool to_vertical,
                                                  Client client) {
  if (!from || !from->GetWidget() || !from->GetWidget()->IsVisible() ||
      from->GetWidget()->IsMinimized() || !from->GetWidget()->GetLayer() ||
      from->GetVisibleBounds().IsEmpty() || !motion::ShouldAnimate() ||
      !base::FeatureList::IsEnabled(kElvindTabLayoutSwitch)) {
    return nullptr;
  }
  auto result =
      base::WrapUnique(new LayoutSwitch(to_vertical, std::move(client)));
  ::ui::Layer* const window = from->GetWidget()->GetLayer();
  result->stage_ = ::ui::Layer::Create(::ui::LAYER_NOT_DRAWN);
  result->stage_->SetBounds(gfx::Rect(window->size()));
  window->Add(result->stage_.get());
  window->StackAtTop(result->stage_.get());
  result->from_side_.region =
      from->ConvertRectToWidget(from->GetLocalBounds());
  result->Capture(from, result->from_side_);
  if (!to_vertical) {
    result->column_width_ = from->width();
  }
  // First the layout at the end of the way, to know where things go.
  result->open_ = to_vertical ? 1 : 0;
  // The page is still as it was.
  result->open_for_page_ = 1 - result->open_;
  return result;
}

LayoutSwitch::LayoutSwitch(bool to_vertical, Client client)
    : to_vertical_(to_vertical), client_(std::move(client)) {}

LayoutSwitch::~LayoutSwitch() {
  clock_.set_delegate(nullptr);
}

void LayoutSwitch::Arrive(views::View* to, bool vertical) {
  if (!active_ || !to->GetWidget()) {
    return;
  }
  if (duration_ > 0) {
    // Back from where it is.
    if (vertical == to_vertical_) {
      clock_.Show();
    } else {
      clock_.Hide();
    }
    tabs_state_ = client_.tabs_state.Run();
    Update();
    return;
  }
  client_.relayout.Run();
  to->GetWidget()->LayoutRootViewIfNecessary();
  if (to_vertical_) {
    column_width_ = to->width();
  }
  to_.SetView(to);
  to_side_.region = to->ConvertRectToWidget(to->GetLocalBounds());
  Capture(to, to_side_);
  client_.hide_strips.Run(true);
  tabs_state_ = client_.tabs_state.Run();

  const double count = std::max<size_t>(to_side_.items.size(), 1);
  stagger_ = std::min(kStagger, kMaxStagger / count);
  duration_ = kFold + kUnroll + stagger_ * (count - 1);
  clock_.SetSlideDuration(base::Milliseconds(duration_));
  clock_.SetTweenType(gfx::Tween::LINEAR);
  motion::StepPerFrame(clock_, to->GetWidget());
  clock_.Show();
  Update();
}

void LayoutSwitch::Capture(views::View* strip, Side& side) {
  side.items.clear();
  side.lines.clear();
  // In the coordinates of the strip: it may be partly out of the window.
  struct Found {
    raw_ptr<views::View> view;
    gfx::Rect bounds;
    gfx::Rect seen;
  };
  std::vector<Found> items, lines;
  auto walk = [&](auto& self, views::View* view, const gfx::Vector2d& offset,
                  const gfx::Rect& clip) -> void {
    for (views::View* child : view->GetChildrenInZOrder()) {
      if (!child->GetVisible() || child->size().IsEmpty()) {
        continue;
      }
      const gfx::Rect bounds = child->GetMirroredBounds() + offset;
      const gfx::Rect seen = gfx::IntersectRects(bounds, clip);
      const Kind kind = KindOf(child);
      // The buttons on top of the column stay on it: they are not hidden. A tab
      // that is still appearing counts: here it comes in with the others.
      if (seen.IsEmpty() ||
          child->GetClassName() == "VerticalTabStripTopContainer" ||
          (kind != Kind::kItem && child->layer() &&
           child->layer()->GetTargetOpacity() < 0.05f)) {
        continue;
      }
      if (kind == Kind::kOther) {
        self(self, child, bounds.OffsetFromOrigin(), seen);
      } else {
        (kind == Kind::kItem ? items : lines).push_back({child, bounds, seen});
      }
    }
  };
  walk(walk, strip, gfx::Vector2d(), strip->GetLocalBounds());

  const bool column = (&side == &to_side_) == to_vertical_;
  std::ranges::stable_sort(items, {}, [&](const Found& found) {
    const gfx::Rect& at = found.bounds;
    return column ? std::pair(at.y(), at.x()) : std::pair(at.x(), at.y());
  });
  const gfx::Vector2d origin = side.region.OffsetFromOrigin();
  for (auto [found, pieces] : {std::pair(&lines, &side.lines),
                               std::pair(&items, &side.items)}) {
    for (const Found& one : *found) {
      pieces->push_back(std::make_unique<Piece>(
          stage_.get(), TakePicture(one.view), one.bounds + origin,
          one.seen + origin));
    }
  }
}

void LayoutSwitch::Update() {
  const double t = clock_.GetCurrentValue() * duration_;
  // The new strip is complete now: titles, icons and sizes.
  if (!retaken_ && t >= kFold) {
    retaken_ = true;
    if (views::View* const to = to_.view(); to && clock_.IsShowing()) {
      client_.hide_strips.Run(false);
      // As it is at the end: next to a column that is still closing the row is
      // narrower, and its tabs would jump to their places once it is real.
      open_ = to_vertical_ ? 1 : 0;
      client_.relayout.Run();
      to->GetWidget()->LayoutRootViewIfNecessary();
      // The row may be another one than at the start: see row_can_change().
      to_side_.region = to->ConvertRectToWidget(to->GetLocalBounds());
      Capture(to, to_side_);
      client_.hide_strips.Run(true);
    }
  }

  const double column = Ease(
      motion::kSoft,
      (t - (to_vertical_ ? kColumnOpens : kColumnCloses)) / kColumn);
  const double open = to_vertical_ ? column : 1 - column;
  if (open != open_ || open != open_for_page_) {
    open_ = open_for_page_ = open;
    client_.relayout.Run();
  }

  // What is on the column moves with it, while its edge comes in or goes.
  const gfx::Rect& region =
      (to_vertical_ ? to_side_ : from_side_).region;
  const bool on_right =
      region.CenterPoint().x() > stage_->bounds().width() / 2;
  const double shift = (on_right ? 1 : -1) * (1 - open) * column_width_;
  const double from_shift = to_vertical_ ? 0 : shift;
  const double to_shift = to_vertical_ ? shift : 0;

  // The strip that goes folds into its first item.
  const double fold = Ease(motion::kStandard, t / kFold);
  for (size_t n = 0; n < from_side_.items.size(); ++n) {
    Piece& piece = *from_side_.items[n];
    const gfx::Vector2d way =
        from_side_.items[0]->place().origin() - piece.place().origin();
    const double opacity =
        t >= kFold ? 0 : n ? 1 - (fold - .08) / .4 : 1 - (fold - .75) / .25;
    piece.Show(from_shift + (to_vertical_ ? way.x() * fold : 0),
               to_vertical_ ? 0 : way.y() * fold, opacity);
  }
  // The one that comes unrolls, one item after the other.
  for (size_t n = 0; n < to_side_.items.size(); ++n) {
    const double x = Ease(motion::kSoft, (t - kFold - n * stagger_) / kUnroll);
    to_side_.items[n]->Show(to_shift - (to_vertical_ ? 0 : kSlideAlong * (1 - x)),
                            to_vertical_ ? -kSlideDown * (1 - x) : 0, x * 1.3);
  }
  for (const auto& line : from_side_.lines) {
    line->Show(from_shift, 0, 1 - t / kLinesOut);
  }
  for (const auto& line : to_side_.lines) {
    line->Show(to_shift, 0, (t - duration_ + kLinesIn) / kLinesIn);
  }
}

void LayoutSwitch::Finish() {
  if (!active_) {
    return;
  }
  active_ = false;
  open_ = clock_.IsShowing() == to_vertical_ ? 1 : 0;
  client_.hide_strips.Run(false);
  client_.relayout.Run();
  from_side_.items.clear();
  from_side_.lines.clear();
  to_side_.items.clear();
  to_side_.lines.clear();
  stage_.reset();
  to_.SetView(nullptr);
}

void LayoutSwitch::AnimationProgressed(const gfx::Animation* animation) {
  if (!active_) {
    return;
  }
  // A window of another size, or other tabs: the pictures are old.
  if (!stage_->parent() || stage_->parent()->size() != stage_->size() ||
      client_.tabs_state.Run() != tabs_state_) {
    Finish();
    return;
  }
  Update();
}

void LayoutSwitch::AnimationEnded(const gfx::Animation* animation) {
  Finish();
}

}  // namespace elvind::tabs

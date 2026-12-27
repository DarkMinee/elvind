// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/toolbar/side_panel_sections.h"

#include <algorithm>
#include <array>
#include <memory>

#include "base/functional/bind.h"
#include "base/task/sequenced_task_runner.h"
#include "cc/paint/paint_flags.h"
#include "cc/paint/paint_shader.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "elvind/motion/motion.h"
#include "elvind/motion/motion_tokens.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkPoint.h"
#include "ui/accessibility/ax_enums.mojom-shared.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/border.h"
#include "ui/views/controls/button/label_button.h"
#include "ui/views/layout/box_layout.h"

namespace elvind::toolbar {

namespace {
constexpr int kViewId = 0x456C53;
constexpr int kHeight = 36;
}  // namespace

SidePanelSections::SidePanelSections(
    const std::vector<Section>& sections,
    int selected,
    base::RepeatingCallback<void(int)> chosen)
    : chosen_(std::move(chosen)) {
  SetID(kViewId);
  GetViewAccessibility().SetRole(ax::mojom::Role::kTabList);
  auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>());
  layout->set_minimum_cross_axis_size(kHeight);
  layout->set_cross_axis_alignment(views::LayoutAlignment::kStretch);
  for (const Section& section : sections) {
    auto* button = AddChildView(std::make_unique<views::LabelButton>(
        base::BindRepeating(&SidePanelSections::OnPressed,
                            base::Unretained(this), section.id),
        section.name));
    button->SetHorizontalAlignment(gfx::ALIGN_CENTER);
    button->SetBorder(views::CreateEmptyBorder(gfx::Insets::VH(0, 6)));
    button->SetTooltipText(section.full_name);
    button->GetViewAccessibility().SetRole(ax::mojom::Role::kTab);
    button->GetViewAccessibility().SetName(section.full_name);
    button->SetFocusBehavior(views::View::FocusBehavior::ALWAYS);
    if (section.id == selected) {
      selected_ = ids_.size();
    }
    ids_.push_back(section.id);
  }
}

SidePanelSections::~SidePanelSections() = default;

// static
SidePanelSections* SidePanelSections::In(views::View* root) {
  return root ? static_cast<SidePanelSections*>(root->GetViewByID(kViewId))
              : nullptr;
}

void SidePanelSections::Select(int id) {
  const auto it = std::ranges::find(ids_, id);
  if (it == ids_.end() || it - ids_.begin() == selected_) {
    return;
  }
  from_ = CurrentUnderline();
  previous_ = selected_;
  selected_ = it - ids_.begin();
  UpdateColors();
  if (!elvind::motion::ShouldAnimate()) {
    SchedulePaint();
    return;
  }
  glide_.Reset(0);
  glide_.SetSlideDuration(elvind::motion::kShort);
  glide_.SetTweenType(elvind::motion::kSoftTween);
  glide_.Show();
}

int SidePanelSections::DirectionTo(int id) const {
  const int index = std::ranges::find(ids_, id) - ids_.begin();
  // A click selects the section before it is shown.
  return index < (index == selected_ ? previous_ : selected_) ? -1 : 1;
}

void SidePanelSections::ContinueFrom(const SidePanelSections& old) {
  if (!old.glide_.is_animating()) {
    return;
  }
  from_ = old.CurrentUnderline();
  glide_.Reset(0);
  glide_.SetSlideDuration(base::Milliseconds(120));
  glide_.SetTweenType(elvind::motion::kSoftTween);
  glide_.Show();
}

void SidePanelSections::OnPressed(int id) {
  if (id == ids_[selected_]) {
    return;
  }
  Select(id);
  // Later: showing the section replaces this header.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(chosen_, id));
}

gfx::RectF SidePanelSections::UnderlineFor(int index) const {
  const gfx::Rect button = children()[index]->GetMirroredBounds();
  return gfx::RectF(button.x() + 6, height() - 2, button.width() - 12, 2);
}

gfx::RectF SidePanelSections::CurrentUnderline() const {
  const gfx::RectF to = UnderlineFor(selected_);
  if (!glide_.is_animating()) {
    return to;
  }
  return gfx::Tween::RectFValueBetween(glide_.GetCurrentValue(), from_, to);
}

void SidePanelSections::OnPaint(gfx::Canvas* canvas) {
  views::View::OnPaint(canvas);
  if (children().empty()) {
    return;
  }
  const gfx::RectF line = CurrentUnderline();
  const SkPoint points[] = {{line.x(), 0}, {line.right(), 0}};
  const std::array<SkColor4f, 2> colors = {
      SkColor4f::FromColor(elvind::motion::kElioViolet),
      SkColor4f::FromColor(elvind::motion::kElioPeach)};
  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setShader(cc::PaintShader::MakeLinearGradient(
      points, colors.data(), nullptr, colors.size(), SkTileMode::kClamp));
  canvas->DrawRoundRect(line, 1, flags);
}

void SidePanelSections::OnThemeChanged() {
  views::View::OnThemeChanged();
  UpdateColors();
}

void SidePanelSections::UpdateColors() {
  const ui::ColorProvider* provider = GetColorProvider();
  if (!provider) {
    return;
  }
  const SkColor strong = provider->GetColor(kColorSidePanelEntryTitle);
  const SkColor dim = provider->GetColor(kColorSidePanelHeaderButtonIcon);
  for (size_t i = 0; i < children().size(); ++i) {
    auto* button = static_cast<views::LabelButton*>(children()[i].get());
    const bool selected = static_cast<int>(i) == selected_;
    button->SetEnabledTextColors(selected ? strong : dim);
    button->SetTextColor(views::Button::STATE_HOVERED, strong);
    button->SetTextColor(views::Button::STATE_PRESSED, strong);
    button->GetViewAccessibility().SetIsSelected(selected);
  }
}

void SidePanelSections::AnimationProgressed(const gfx::Animation* animation) {
  SchedulePaint();
}

void SidePanelSections::AnimationEnded(const gfx::Animation* animation) {
  SchedulePaint();
}

BEGIN_METADATA(SidePanelSections)
END_METADATA

}  // namespace elvind::toolbar

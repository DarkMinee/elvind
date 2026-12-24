// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/tabs/group_icon_picker.h"

#include <memory>
#include <string>
#include <utility>

#include "base/i18n/case_conversion.h"
#include "base/strings/string_util.h"
#include "cc/paint/paint_flags.h"
#include "chrome/grit/generated_resources.h"
#include "elvind/tabs/group_icons.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/vector2d.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/animation/ink_drop.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/label.h"
#include "ui/views/style/typography.h"
#include "ui/views/style/typography_provider.h"

namespace elvind::tabs {

namespace {

constexpr int kColumns = 6;
constexpr int kChoiceHeight = 32;
constexpr int kGap = 4;
constexpr int kTitleGap = 6;
constexpr int kCornerRadius = 8;
constexpr int kIconSize = 18;
// The colours of the same bubble are group 0.
constexpr int kViewGroup = 1;

}  // namespace

class GroupIconPicker::Choice : public views::Button {
  METADATA_HEADER(Choice, views::Button)

 public:
  // Without an icon it is the first letter.
  Choice(PressedCallback callback, const GroupIcon* icon)
      : views::Button(std::move(callback)),
        icon_(icon ? &*icon->icon : nullptr) {
    if (icon) {
      const std::u16string name =
          l10n_util::GetStringUTF16(icon->name_message_id);
      GetViewAccessibility().SetName(name);
      SetTooltipText(name);
    }
    SetGroup(kViewGroup);
    SetInstallFocusRingOnFocus(true);
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(),
                                                  kCornerRadius);
    views::InkDrop::Get(this)->SetMode(views::InkDropHost::InkDropMode::OFF);
    GetViewAccessibility().SetRole(ax::mojom::Role::kRadioButton);
    UpdateAccessibleCheckedState();
  }

  void SetText(std::u16string text) {
    text_ = std::move(text);
    GetViewAccessibility().SetName(text_);
    SchedulePaint();
  }

  bool picked() const { return picked_; }
  void SetPicked(bool picked) {
    picked_ = picked;
    UpdateAccessibleCheckedState();
    SchedulePaint();
  }

  // views::Button:
  void UpdateAccessibleCheckedState() override {
    GetViewAccessibility().SetCheckedState(
        picked_ ? ax::mojom::CheckedState::kTrue
                : ax::mojom::CheckedState::kFalse);
  }
  // The Tab key goes to the chosen one only, the arrows to the others.
  bool IsGroupFocusTraversable() const override { return false; }
  views::View* GetSelectedViewForGroup(int group) override {
    return parent()->GetSelectedViewForGroup(group);
  }
  void StateChanged(ButtonState old_state) override {
    views::Button::StateChanged(old_state);
    SchedulePaint();
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const ui::ColorProvider* const colors = GetColorProvider();
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    const bool hovered =
        GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
    if (picked_ || hovered) {
      flags.setColor(colors->GetColor(
          picked_ ? ui::kColorSysPrimary : ui::kColorSysStateHoverOnSubtle));
      canvas->DrawRoundRect(gfx::RectF(GetLocalBounds()), kCornerRadius, flags);
    }
    const SkColor ink = colors->GetColor(picked_ ? ui::kColorSysOnPrimary
                                                 : ui::kColorSysOnSurface);
    if (icon_) {
      gfx::ScopedCanvas scoped(canvas);
      canvas->Translate(gfx::Vector2d((width() - kIconSize) / 2,
                                      (height() - kIconSize) / 2));
      gfx::PaintVectorIcon(canvas, *icon_, kIconSize, ink);
      return;
    }
    if (!picked_) {
      gfx::RectF outline(GetLocalBounds());
      outline.Inset(0.5f);
      flags.setStyle(cc::PaintFlags::kStroke_Style);
      flags.setStrokeWidth(1);
      flags.setColor(colors->GetColor(ui::kColorSysTonalOutline));
      canvas->DrawRoundRect(outline, kCornerRadius, flags);
    }
    canvas->DrawStringRectWithFlags(
        text_,
        views::TypographyProvider::Get().GetFont(views::style::CONTEXT_LABEL,
                                                 views::style::STYLE_BODY_3),
        ink, GetLocalBounds(), gfx::Canvas::TEXT_ALIGN_CENTER);
  }

 private:
  const raw_ptr<const gfx::VectorIcon> icon_;
  std::u16string text_;
  bool picked_ = false;
};

BEGIN_METADATA(GroupIconPicker, Choice)
END_METADATA

GroupIconPicker::GroupIconPicker(std::u16string_view name,
                                 std::string_view picked,
                                 PickedCallback callback)
    : callback_(std::move(callback)) {
  const std::u16string title =
      l10n_util::GetStringUTF16(IDS_ELVIND_GROUP_ICON_TITLE);
  GetViewAccessibility().SetRole(ax::mojom::Role::kRadioGroup);
  GetViewAccessibility().SetName(title);
  title_ = AddChildView(std::make_unique<views::Label>(
      title, views::style::CONTEXT_LABEL, views::style::STYLE_BODY_4));
  title_->SetEnabledColor(ui::kColorSysOnSurfaceSubtle);
  title_->SetHorizontalAlignment(gfx::ALIGN_LEFT);

  const base::span<const GroupIcon> icons = GetGroupIcons();
  size_t chosen = 0;
  for (size_t i = 0; i <= icons.size(); ++i) {
    const GroupIcon* const icon = i == 0 ? nullptr : &icons[i - 1];
    if (icon && icon->id == picked) {
      chosen = i;
    }
    choices_.push_back(AddChildView(std::make_unique<Choice>(
        base::BindRepeating(&GroupIconPicker::Pick, base::Unretained(this), i),
        icon)));
  }
  choices_[chosen]->SetPicked(true);
  SetGroupName(name);
}

GroupIconPicker::~GroupIconPicker() = default;

void GroupIconPicker::SetGroupName(std::u16string_view name) {
  const std::u16string initial = base::i18n::ToUpper(
      FirstLetter(base::TrimWhitespace(name, base::TRIM_ALL)));
  choices_[0]->SetText(
      initial.empty()
          ? l10n_util::GetStringUTF16(IDS_ELVIND_GROUP_ICON_INITIAL)
          : l10n_util::GetStringFUTF16(IDS_ELVIND_GROUP_ICON_INITIAL_LETTER,
                                       initial));
}

gfx::Size GroupIconPicker::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  const int rows = 1 + (choices_.size() - 1 + kColumns - 1) / kColumns;
  return gfx::Size(kColumns * kChoiceHeight + (kColumns - 1) * kGap,
                   title_->GetPreferredSize().height() + kTitleGap +
                       rows * kChoiceHeight + (rows - 1) * kGap);
}

void GroupIconPicker::Layout(PassKey) {
  const int title_height = title_->GetPreferredSize().height();
  title_->SetBounds(0, 0, width(), title_height);
  int y = title_height + kTitleGap;
  choices_[0]->SetBounds(0, y, width(), kChoiceHeight);
  y += kChoiceHeight + kGap;
  const float step = (width() + kGap) / static_cast<float>(kColumns);
  for (size_t i = 1; i < choices_.size(); ++i) {
    const int column = (i - 1) % kColumns;
    const int row = (i - 1) / kColumns;
    const int x = column * step;
    choices_[i]->SetBounds(x, y + row * (kChoiceHeight + kGap),
                           static_cast<int>((column + 1) * step) - kGap - x,
                           kChoiceHeight);
  }
}

views::View* GroupIconPicker::GetSelectedViewForGroup(int group) {
  for (Choice* const choice : choices_) {
    if (choice->picked()) {
      return choice;
    }
  }
  return nullptr;
}

void GroupIconPicker::Pick(size_t index) {
  if (choices_[index]->picked()) {
    return;
  }
  for (size_t i = 0; i < choices_.size(); ++i) {
    choices_[i]->SetPicked(i == index);
  }
  callback_.Run(index == 0 ? std::string_view()
                           : GetGroupIcons()[index - 1].id);
}

BEGIN_METADATA(GroupIconPicker)
END_METADATA

}  // namespace elvind::tabs

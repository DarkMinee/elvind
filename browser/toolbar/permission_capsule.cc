// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/toolbar/permission_capsule.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

#include "base/strings/string_util.h"
#include "base/strings/string_number_conversions.h"
#include "base/time/time.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/grit/generated_resources.h"
#include "elvind/motion/motion.h"
#include "elvind/motion/motion_tokens.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/accessibility/ax_enums.mojom-shared.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/layer.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/gfx/text_utils.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/animation/animation_builder.h"
#include "ui/views/background.h"
#include "ui/views/controls/focus_ring.h"
#include "ui/views/controls/highlight_path_generator.h"

namespace elvind::toolbar {

namespace {

// Around one icon the capsule is a circle.
constexpr int kPadding = 2;
constexpr int kCell = 20;
constexpr int kIcon = 16;
constexpr int kMoreHeight = 18;
constexpr int kMorePadding = 5;
constexpr int kMoreMargin = 2;
constexpr int kLabelLeft = 3;
constexpr int kLabelRight = 7;
constexpr int kDot = 4;
// The exclamation mark, from the middle of the icon.
constexpr float kMarkCenter = 5;
constexpr float kMarkRadius = 4.5f;
// Places for what is not in use.
constexpr size_t kPlaces = 2;

// The choreography, in milliseconds.
constexpr double kLeave = 160;
constexpr double kMove = 320;
constexpr double kWidth = 300;
constexpr double kEnterDelay = 60;
constexpr double kEnter = 280;
constexpr double kSwapOut = 120;
constexpr double kSwapIn = 260;
constexpr base::TimeDelta kNotice = base::Milliseconds(2500);

constexpr SkColor kLightViolet = SkColorSetRGB(0xC9, 0xA7, 0xFF);
constexpr SkColor kLabelOnDark = SkColorSetRGB(0xE6, 0xDC, 0xFF);
constexpr SkColor kGrey = SkColorSetRGB(0x8D, 0x8D, 0x9A);
constexpr SkColor kMarkInk = SkColorSetRGB(0x3A, 0x17, 0x08);
constexpr SkColor kDotColor = SkColorSetRGB(0xFF, 0x8A, 0x7A);

float Ease(gfx::Tween::Type tween,
           double elapsed,
           double start,
           double length) {
  return gfx::Tween::CalculateValue(
      tween, std::clamp((elapsed - start) / length, 0.0, 1.0));
}

float Mix(float value, float from, float to) {
  return from + (to - from) * value;
}

}  // namespace

PermissionCapsule::PermissionCapsule(PressedCallback pressed)
    : pressed_(std::move(pressed)),
      move_(base::Milliseconds(1),
            gfx::LinearAnimation::kDefaultFrameRate,
            this) {
  SetVisible(false);
  SetFocusBehavior(FocusBehavior::ACCESSIBLE_ONLY);
  views::InstallPillHighlightPathGenerator(this);
  views::FocusRing::Install(this);
  GetViewAccessibility().SetRole(ax::mojom::Role::kButton);
  label_font_ = label_font_.DeriveWithSizeDelta(12 - label_font_.GetFontSize());
  more_font_ = more_font_.DeriveWithSizeDelta(11 - more_font_.GetFontSize());
  label_slide_.SetTweenType(elvind::motion::kSoftTween);
}

PermissionCapsule::~PermissionCapsule() = default;

void PermissionCapsule::SetEntries(std::vector<Entry> entries, bool animate) {
  std::u16string notice;
  for (const Entry& entry : entries) {
    if (notice.empty() && !entry.notice.empty()) {
      notice = entry.notice;
      notice_type_ = entry.type;
    }
  }
  // A notice leaves with its permission.
  if (label_timer_.IsRunning() &&
      std::ranges::none_of(entries, [this](const Entry& entry) {
        return entry.type == notice_type_;
      })) {
    label_timer_.Stop();
    HideLabel();
  }

  const auto in_use =
      std::ranges::count_if(entries, [](const Entry& e) { return e.in_use; });
  size_t shown = std::max<size_t>(in_use, std::min(kPlaces, entries.size()));
  std::vector<Cell> cells;
  float x = kPadding;
  for (size_t i = 0; i < shown; ++i) {
    Cell cell;
    cell.type = entries[i].type;
    cell.icon = entries[i].icon;
    cell.blocked = entries[i].blocked;
    cell.in_use = entries[i].in_use;
    cell.system_off = entries[i].system_off;
    cell.x = x;
    cell.width = kCell;
    x += kCell;
    cells.push_back(cell);
  }
  if (entries.size() > shown) {
    Cell cell;
    cell.more = entries.size() - shown;
    cell.x = x + kMoreMargin;
    cell.width =
        gfx::GetStringWidth(u"+" + base::NumberToString16(cell.more),
                            more_font_) +
        2 * kMorePadding;
    x = cell.x + cell.width + 1;
    cells.push_back(cell);
  }
  const float width = cells.empty() ? 0 : x + kPadding;

  std::vector<std::u16string> names;
  for (const Entry& entry : entries) {
    names.push_back(entry.name);
  }
  entries_ = std::move(entries);
  shown_ = shown;

  const bool same =
      cells.size() == to_.size() &&
      std::ranges::equal(cells, to_, [](const Cell& a, const Cell& b) {
        return a.SameAs(b) && a.blocked == b.blocked && a.in_use == b.in_use &&
               a.system_off == b.system_off && a.more == b.more;
      });
  animate = animate && elvind::motion::ShouldAnimate();
  if (!same || !animate) {
    from_ = CurrentCells();
    from_width_ = CurrentIconsWidth();
    from_opacity_ = CurrentOpacity();
    move_.Stop();
    to_ = std::move(cells);
    to_width_ = width;
    to_opacity_ = to_.empty() ? 0 : 1;
    // An empty capsule folds up as it is.
    const bool leaving =
        !to_.empty() && std::ranges::any_of(from_, [this](const Cell& cell) {
          return std::ranges::none_of(
              to_, [&cell](const Cell& other) { return other.SameAs(cell); });
        });
    hold_ = leaving ? kLeave : 0;
    if (animate) {
      if (!to_.empty()) {
        SetVisible(true);
      }
      move_.SetDuration(base::Milliseconds(hold_ + kMove + kEnterDelay));
      move_.Start();
    } else {
      from_.clear();
      from_width_ = to_width_;
      from_opacity_ = to_opacity_;
      SetVisible(!to_.empty());
      if (!list_open_) {
        label_timer_.Stop();
        label_slide_.Reset(0);
      }
    }
    GetViewAccessibility().SetName(
        base::JoinString(names, u", "),
        names.empty() ? ax::mojom::NameFrom::kAttributeExplicitlyEmpty
                      : ax::mojom::NameFrom::kAttribute);
    Changed();
  }

  if (!notice.empty() && !list_open_) {
    ShowLabel(notice);
    label_timer_.Start(FROM_HERE, kNotice, this, &PermissionCapsule::HideLabel);
    GetViewAccessibility().AnnounceAlert(notice);
  }
}

void PermissionCapsule::SetListOpen(bool open) {
  if (list_open_ == open) {
    return;
  }
  list_open_ = open;
  if (!open) {
    HideLabel();
    return;
  }
  label_timer_.Stop();
  ShowLabel(entries_.size() == 1
                ? entries_[0].name
                : l10n_util::GetPluralStringFUTF16(
                      IDS_ELVIND_PERMISSION_COUNT,
                      static_cast<int>(entries_.size())));
}

void PermissionCapsule::SetJoined(bool joined) {
  if (joined_ != joined) {
    joined_ = joined;
    SchedulePaint();
  }
}

SkColor PermissionCapsule::GetCapsuleColor() const {
  return color_utils::AlphaBlend(
      elvind::motion::kElioViolet,
      GetColorProvider()->GetColor(kColorOmniboxChipBackground),
      hovered_ ? 0.28f : 0.18f);
}

void PermissionCapsule::ShowLabel(const std::u16string& text) {
  label_ = text;
  label_text_width_ = gfx::GetStringWidth(label_, label_font_);
  if (elvind::motion::ShouldAnimate()) {
    label_slide_.SetSlideDuration(elvind::motion::kMedium);
    label_slide_.Show();
  } else {
    label_slide_.Reset(1);
  }
  Changed();
}

void PermissionCapsule::HideLabel() {
  if (elvind::motion::ShouldAnimate()) {
    label_slide_.SetSlideDuration(elvind::motion::kShort);
    label_slide_.Hide();
  } else {
    label_slide_.Reset(0);
  }
  Changed();
}

double PermissionCapsule::Elapsed() const {
  return move_.is_animating()
             ? move_.GetCurrentValue() * (hold_ + kMove + kEnterDelay)
             : 1e6;
}

std::vector<PermissionCapsule::Cell> PermissionCapsule::CurrentCells() const {
  if (!move_.is_animating()) {
    return to_;
  }
  const double elapsed = Elapsed();
  std::vector<Cell> cells;
  for (const Cell& old : from_) {
    if (std::ranges::none_of(
            to_, [&old](const Cell& cell) { return cell.SameAs(old); })) {
      Cell cell = old;
      const float gone =
          Ease(elvind::motion::kExitTween, elapsed, 0, kLeave);
      cell.opacity *= 1 - gone;
      cell.scale = Mix(gone, cell.scale, 0.5f);
      if (cell.opacity > 0.01f) {
        cells.push_back(cell);
      }
    }
  }
  for (const Cell& target : to_) {
    Cell cell = target;
    const auto old = std::ranges::find_if(
        from_, [&target](const Cell& c) { return c.SameAs(target); });
    if (old == from_.end()) {
      const float in = Ease(elvind::motion::kSoftTween, elapsed,
                            hold_ + kEnterDelay, kEnter);
      cell.opacity = in;
      cell.scale = Mix(in, 0.5f, 1);
    } else {
      const float moved =
          Ease(elvind::motion::kSoftTween, elapsed, hold_, kMove);
      cell.x = Mix(moved, old->x, target.x);
      cell.width = Mix(moved, old->width, target.width);
      cell.opacity = Mix(moved, old->opacity, 1);
      cell.scale = Mix(moved, old->scale, 1);
      if (old->blocked != target.blocked ||
          old->system_off != target.system_off) {
        // The crossed-out icon, or the one with the mark, takes the place of
        // the plain one, or the other way round.
        if (elapsed < kSwapOut) {
          cell.icon = old->icon;
          cell.blocked = old->blocked;
          cell.system_off = old->system_off;
          cell.opacity = 1 - elapsed / kSwapOut;
        } else {
          const float in =
              Ease(elvind::motion::kSoftTween, elapsed, kSwapOut, kSwapIn);
          cell.opacity = in;
          cell.scale = Mix(in, 0.7f, 1);
        }
      }
    }
    cells.push_back(cell);
  }
  return cells;
}

float PermissionCapsule::CurrentIconsWidth() const {
  return Mix(Ease(elvind::motion::kSoftTween, Elapsed(), hold_, kWidth),
             from_width_, to_width_);
}

float PermissionCapsule::CurrentOpacity() const {
  return Mix(Ease(elvind::motion::kSoftTween, Elapsed(), 0, kWidth),
             from_opacity_, to_opacity_);
}

float PermissionCapsule::LabelWidth() const {
  return (label_text_width_ + kLabelLeft + kLabelRight) *
         label_slide_.GetCurrentValue();
}

gfx::Size PermissionCapsule::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  return gfx::Size(std::ceil(CurrentIconsWidth() + LabelWidth()), kHeight);
}

void PermissionCapsule::OnPaint(gfx::Canvas* canvas) {
  views::View::OnPaint(canvas);
  const float opacity = CurrentOpacity();
  if (opacity <= 0.01f || !GetColorProvider()) {
    return;
  }
  const bool on_dark = color_utils::IsDark(
      GetColorProvider()->GetColor(kColorOmniboxChipBackground));
  const SkColor violet = on_dark ? kLightViolet : elvind::motion::kElioViolet;
  const SkColor text = on_dark ? kLabelOnDark : elvind::motion::kElioViolet;
  const SkColor grey =
      on_dark ? kGrey : GetColorProvider()->GetColor(kColorOmniboxActionIcon);

  const gfx::RectF pill(0, 0, width(), height());
  if (!joined_) {
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(
        SkColorSetA(GetCapsuleColor(), static_cast<U8CPU>(255 * opacity)));
    canvas->DrawRoundRect(pill, pill.height() / 2, flags);
  }

  gfx::ScopedCanvas scoped(canvas);
  canvas->ClipRect(pill);
  for (const Cell& cell : CurrentCells()) {
    const float alpha = cell.opacity * opacity;
    const gfx::PointF center(cell.x + cell.width / 2, height() / 2.0f);
    gfx::ScopedCanvas cell_canvas(canvas);
    canvas->Translate(gfx::ToRoundedVector2d(center.OffsetFromOrigin()));
    canvas->Scale(cell.scale, cell.scale);
    if (cell.more > 0) {
      cc::PaintFlags flags;
      flags.setAntiAlias(true);
      flags.setColor(SkColorSetA(elvind::motion::kElioViolet,
                                 static_cast<U8CPU>(0x4D * alpha)));
      const gfx::RectF chip(-cell.width / 2, -kMoreHeight / 2, cell.width,
                            kMoreHeight);
      canvas->DrawRoundRect(chip, kMoreHeight / 2, flags);
      canvas->DrawStringRectWithFlags(
          u"+" + base::NumberToString16(cell.more), more_font_,
          SkColorSetA(text, static_cast<U8CPU>(255 * alpha)),
          gfx::ToEnclosingRect(chip),
          gfx::Canvas::TEXT_ALIGN_CENTER | gfx::Canvas::NO_SUBPIXEL_RENDERING);
      continue;
    }
    if (!cell.icon) {
      continue;
    }
    cc::PaintFlags flags;
    flags.setAlphaf(alpha);
    canvas->DrawImageInt(
        gfx::CreateVectorIcon(*cell.icon, kIcon, cell.blocked ? grey : violet),
        -kIcon / 2, -kIcon / 2, flags);
    if (cell.system_off) {
      // Allowed, but Windows blocks it: an exclamation mark over the corner of
      // the icon, with a thin gap around it.
      const gfx::PointF mark(kMarkCenter, kMarkCenter);
      cc::PaintFlags paint;
      paint.setAntiAlias(true);
      paint.setColor(
          SkColorSetA(GetCapsuleColor(), static_cast<U8CPU>(255 * alpha)));
      canvas->DrawCircle(mark, kMarkRadius + 1, paint);
      paint.setColor(SkColorSetA(elvind::motion::kElioPeach,
                                 static_cast<U8CPU>(255 * alpha)));
      canvas->DrawCircle(mark, kMarkRadius, paint);
      paint.setColor(SkColorSetA(kMarkInk, static_cast<U8CPU>(255 * alpha)));
      canvas->DrawRoundRect(gfx::RectF(mark.x() - 0.75f, mark.y() - 3, 1.5f,
                                       3.75f),
                            0.75f, paint);
      canvas->DrawCircle(gfx::PointF(mark.x(), mark.y() + 2.25f), 0.85f,
                         paint);
    }
  }

  if (const float label = LabelWidth(); label > 0.5f) {
    const float left = CurrentIconsWidth();
    gfx::ScopedCanvas label_canvas(canvas);
    canvas->ClipRect(gfx::RectF(left - kPadding, 0, label, height()));
    canvas->DrawStringRectWithFlags(
        label_, label_font_,
        SkColorSetA(text, static_cast<U8CPU>(
                              255 * opacity * label_slide_.GetCurrentValue())),
        gfx::Rect(std::round(left) - kPadding + kLabelLeft, 0,
                  std::ceil(label_text_width_) + 1, height()),
        gfx::Canvas::TEXT_ALIGN_LEFT | gfx::Canvas::NO_SUBPIXEL_RENDERING |
            gfx::Canvas::NO_ELLIPSIS);
  }
}

void PermissionCapsule::OnThemeChanged() {
  views::View::OnThemeChanged();
  SchedulePaint();
}

std::vector<const PermissionCapsule::Entry*> PermissionCapsule::EntriesAt(
    int x) const {
  std::vector<const Entry*> found;
  for (const Cell& cell : to_) {
    if (x < cell.x || x >= cell.x + cell.width) {
      continue;
    }
    for (size_t i = 0; i < entries_.size(); ++i) {
      if (cell.more > 0 ? i >= shown_
                        : i < shown_ && entries_[i].type == cell.type) {
        found.push_back(&entries_[i]);
      }
    }
    return found;
  }
  for (const Entry& entry : entries_) {
    found.push_back(&entry);
  }
  return found;
}

std::u16string PermissionCapsule::GetRenderedTooltipText(
    const gfx::Point& p) const {
  std::vector<std::u16string> lines;
  for (const Entry* entry : EntriesAt(GetMirroredXInView(p.x()))) {
    lines.push_back(
        entry->in_use ? l10n_util::GetStringFUTF16(IDS_ELVIND_PERMISSION_IN_USE,
                                                   entry->name)
        : entry->system_off
            ? l10n_util::GetStringFUTF16(IDS_ELVIND_PERMISSION_SYSTEM_OFF,
                                         entry->name)
            : entry->name);
  }
  return base::JoinString(lines, u"\n");
}

bool PermissionCapsule::OnMousePressed(const ui::MouseEvent& event) {
  // Pressing closes the open list: that click must not open it again.
  pressed_while_open_ = list_open_;
  return event.IsOnlyLeftMouseButton();
}

void PermissionCapsule::OnMouseReleased(const ui::MouseEvent& event) {
  if (pressed_while_open_ || !HitTestPoint(event.location())) {
    return;
  }
  std::vector<ContentSettingsType> types;
  for (const Entry* entry : EntriesAt(GetMirroredXInView(event.x()))) {
    types.push_back(entry->type);
  }
  pressed_.Run(types);
}

bool PermissionCapsule::OnKeyPressed(const ui::KeyEvent& event) {
  if (event.key_code() != ui::VKEY_SPACE &&
      event.key_code() != ui::VKEY_RETURN) {
    return false;
  }
  std::vector<ContentSettingsType> types;
  for (const Entry& entry : entries_) {
    types.push_back(entry.type);
  }
  pressed_.Run(types);
  return true;
}

void PermissionCapsule::OnMouseEntered(const ui::MouseEvent& event) {
  hovered_ = true;
  SchedulePaint();
}

void PermissionCapsule::OnMouseExited(const ui::MouseEvent& event) {
  hovered_ = false;
  SchedulePaint();
}

void PermissionCapsule::UpdateDots() {
  std::map<ContentSettingsType, const Cell*> in_use;
  const std::vector<Cell> cells = CurrentCells();
  for (const Cell& cell : cells) {
    if (cell.in_use && cell.more == 0) {
      in_use[cell.type] = &cell;
    }
  }
  for (auto it = dots_.begin(); it != dots_.end();) {
    if (in_use.contains(it->first)) {
      ++it;
      continue;
    }
    views::View* const dot = it->second;
    it = dots_.erase(it);
    RemoveChildViewT(dot);
  }
  for (const auto& [type, cell] : in_use) {
    if (!dots_.contains(type)) {
      views::View* const dot = AddChildView(std::make_unique<views::View>());
      dot->SetCanProcessEventsWithinSubtree(false);
      dot->SetBackground(
          views::CreateRoundedRectBackground(kDotColor, kDot / 2));
      dot->SetPaintToLayer();
      dot->layer()->SetFillsBoundsOpaquely(false);
      dot->layer()->SetOpacity(0.85f);
      if (elvind::motion::ShouldAnimate()) {
        views::AnimationBuilder()
            .Repeatedly()
            .SetDuration(base::Milliseconds(1200))
            .SetOpacity(dot->layer(), 0.35f, gfx::Tween::EASE_IN_OUT)
            .Then()
            .SetDuration(base::Milliseconds(1200))
            .SetOpacity(dot->layer(), 0.85f, gfx::Tween::EASE_IN_OUT);
      }
      dots_[type] = dot;
    }
    dots_[type]->SetBounds(std::round(cell->x + kCell - 1) - kDot, 3, kDot,
                           kDot);
  }
}

void PermissionCapsule::Changed() {
  UpdateDots();
  PreferredSizeChanged();
  SchedulePaint();
}

void PermissionCapsule::AnimationProgressed(const gfx::Animation* animation) {
  Changed();
}

void PermissionCapsule::AnimationEnded(const gfx::Animation* animation) {
  if (animation == &move_) {
    if (to_.empty()) {
      label_timer_.Stop();
      label_slide_.Reset(0);
      SetVisible(false);
    }
  }
  Changed();
}

BEGIN_METADATA(PermissionCapsule)
END_METADATA

}  // namespace elvind::toolbar

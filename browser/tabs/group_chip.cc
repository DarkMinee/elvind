// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/tabs/group_chip.h"

#include <algorithm>
#include <cmath>

#include "base/i18n/case_conversion.h"
#include "base/i18n/rtl.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "cc/paint/paint_flags.h"
#include "elvind/motion/motion.h"
#include "elvind/motion/motion_tokens.h"
#include "elvind/motion/per_frame.h"
#include "elvind/tabs/group_icons.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "elvind/tabs/tab_motion.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/gfx/text_elider.h"
#include "ui/gfx/text_utils.h"
#include "ui/views/style/typography.h"
#include "ui/views/style/typography_provider.h"
#include "ui/views/widget/widget.h"

namespace elvind::tabs {

BASE_FEATURE(kElvindVerticalGroupChips, base::FEATURE_ENABLED_BY_DEFAULT);

namespace {

constexpr int kNameSize = 13;
constexpr int kCountSize = 11;
constexpr int kIconSize = 16;
constexpr int kIconInset = (GroupChip::kSize - kIconSize) / 2;
// Where a name starts after an icon.
constexpr int kNameAfterIcon = 29;
constexpr int kEndPadding = 11;
constexpr int kCountHeight = 16;
constexpr int kCountInset = 6;
constexpr int kSharedSize = 14;
constexpr int kDotSize = 6;
constexpr int kMarkGap = 4;

constexpr int kTextFlags =
    gfx::Canvas::NO_ELLIPSIS | gfx::Canvas::NO_SUBPIXEL_RENDERING;

gfx::FontList Sized(int size, gfx::Font::Weight weight) {
  const gfx::FontList& font = views::TypographyProvider::Get().GetFont(
      views::style::CONTEXT_LABEL, views::style::STYLE_PRIMARY);
  return font.Derive(size - font.GetFontSize(), gfx::Font::NORMAL, weight);
}

SkColor Faded(SkColor color, float opacity) {
  return SkColorSetA(color, base::ClampRound<uint8_t>(
                                SkColorGetA(color) *
                                std::clamp(opacity, 0.0f, 1.0f)));
}

float Between(float from, float to, float value) {
  return from + (to - from) * value;
}

}  // namespace

GroupChip::GroupChip()
    : name_font_(Sized(kNameSize, gfx::Font::Weight::SEMIBOLD)),
      count_font_(Sized(kCountSize, gfx::Font::Weight::NORMAL)) {
  SetCanProcessEventsWithinSubtree(false);
  SetFocusBehavior(FocusBehavior::NEVER);
  closed_.SetSlideDuration(elvind::motion::kShort);
  closed_.SetTweenType(elvind::motion::kSoftTween);
}

GroupChip::~GroupChip() = default;

void GroupChip::SetLook(const Look& look) {
  look_ = look;
  UpdateText();
  SchedulePaint();
}

void GroupChip::SetSwellChanged(base::RepeatingClosure changed) {
  swell_changed_ = std::move(changed);
}

int GroupChip::ShownTabs() const {
  return counting_ ? std::min(counted_, look_.tabs) : look_.tabs;
}

void GroupChip::CountStep() {
  if (counted_ >= look_.tabs) {
    StopCounting();
    return;
  }
  ++counted_;
  if (counted_ == 1) {
    elvind::motion::StepPerFrame(closed_, GetWidget());
    closed_.Show();
  }
  // 3.5% for each tab, at most 6 tabs.
  SwellTo(1 + 0.035f * std::min(counted_, 6), base::Milliseconds(120),
          gfx::Tween::LINEAR);
  count_timer_.Start(FROM_HERE,
                     counted_ < look_.tabs ? GroupFoldStep(look_.tabs)
                                           : base::Milliseconds(370),
                     base::BindOnce(&GroupChip::CountStep,
                                    base::Unretained(this)));
  SchedulePaint();
}

void GroupChip::StopCounting() {
  if (!counting_) {
    return;
  }
  counting_ = false;
  count_timer_.Stop();
  SwellTo(1, base::Milliseconds(260), elvind::motion::kSoftTween);
  SchedulePaint();
}

void GroupChip::SwellTo(float swell,
                        base::TimeDelta duration,
                        gfx::Tween::Type tween) {
  swelling_.Stop();
  swell_from_ = swell_;
  swell_to_ = swell;
  swell_tween_ = tween;
  swelling_.SetDuration(duration);
  elvind::motion::StepPerFrame(swelling_, GetWidget());
  swelling_.Start();
}

void GroupChip::SetClosed(bool closed, bool animate) {
  const bool closes = closed && !is_closed_;
  if (closed != is_closed_) {
    is_closed_ = closed;
    UpdateText();
  }
  if (!closed) {
    StopCounting();
  }
  // One that has no place yet is new (the column has just been made): it is
  // closed already.
  if (!animate || !GetWidget() || !GetWidget()->IsVisible() ||
      size().IsEmpty() || !elvind::motion::ShouldAnimate()) {
    StopCounting();
    if (!closed_.is_animating() || closed != closed_.IsShowing()) {
      closed_.Reset(closed ? 1 : 0);
      SchedulePaint();
    }
    return;
  }
  if (closes && look_.tabs > 0) {
    counting_ = true;
    counted_ = 0;
    count_timer_.Start(
        FROM_HERE, kGroupFoldFirst,
        base::BindOnce(&GroupChip::CountStep, base::Unretained(this)));
    return;
  }
  if (counting_) {
    return;
  }
  elvind::motion::StepPerFrame(closed_, GetWidget());
  if (closed) {
    closed_.Show();
  } else {
    closed_.Hide();
  }
}

void GroupChip::SetOpen(float open, int max_width, int column_width) {
  column_width_ = column_width;
  if (open == open_ && max_width == max_width_) {
    return;
  }
  open_ = open;
  if (max_width != max_width_) {
    max_width_ = max_width;
    UpdateText();
  }
  SchedulePaint();
}

int GroupChip::CountWidth() const {
  return std::max(kCountHeight,
                  gfx::GetStringWidth(base::NumberToString16(look_.tabs),
                                      count_font_) +
                      8);
}

float GroupChip::WidthWhenOpen(bool closed) const {
  float end = text_end_;
  if (look_.shared) {
    end += kMarkGap + kSharedSize;
  }
  if (look_.dot) {
    end += kMarkGap + kDotSize;
  }
  end = std::ceil(end);
  // Only an icon, or nothing: still a square.
  const bool bare = text_.empty() && initial_.empty();
  if (!bare || look_.shared || look_.dot) {
    end += kEndPadding;
  }
  if (closed) {
    end += CountWidth() + kMarkGap;
  }
  return std::clamp<float>(end, kSize, std::max(max_width_, kSize));
}

float GroupChip::CurrentWidth() const {
  return Between(kSize,
                 Between(WidthWhenOpen(false), WidthWhenOpen(true),
                         static_cast<float>(closed_.GetCurrentValue())),
                 open_);
}

int GroupChip::OpenWidth() const {
  return base::ClampCeil(WidthWhenOpen(is_closed_));
}

void GroupChip::UpdateText() {
  const std::u16string name(
      base::TrimWhitespace(look_.name, base::TRIM_ALL));
  initial_.clear();
  text_.clear();
  repeats_initial_ = false;
  if (look_.icon) {
    text_ = name;
    text_x_ = kNameAfterIcon;
  } else {
    const std::u16string_view first = FirstLetter(name);
    initial_ = base::i18n::ToUpper(first);
    const float width = gfx::GetStringWidthF(initial_, name_font_);
    initial_x_ = std::round((kSize - width) / 2);
    if (base::i18n::GetFirstStrongCharacterDirection(name) ==
        base::i18n::RIGHT_TO_LEFT) {
      repeats_initial_ = true;
      text_ = name;
      text_x_ = kEndPadding;
    } else {
      text_ = name.substr(first.length());
      text_x_ = initial_x_ + std::round(width);
    }
  }
  if (!text_.empty()) {
    const float taken = (look_.shared ? kMarkGap + kSharedSize : 0) +
                        (look_.dot ? kMarkGap + kDotSize : 0) + kEndPadding +
                        (is_closed_ ? CountWidth() + kMarkGap : 0);
    text_ = gfx::ElideText(text_, name_font_,
                           std::max(0.0f, max_width_ - text_x_ - taken),
                           gfx::ELIDE_TAIL);
  }
  text_end_ = look_.icon && text_.empty()
                  ? kSize - kIconInset
                  : text_x_ + gfx::GetStringWidthF(text_, name_font_);
}

void GroupChip::OnPaint(gfx::Canvas* canvas) {
  const float chip_width = CurrentWidth();
  const gfx::RectF chip(0, 0, chip_width, kSize);
  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setColor(look_.fill);
  canvas->DrawRoundRect(chip, kCornerRadius, flags);

  {
    gfx::ScopedCanvas scoped(canvas);
    canvas->ClipRect(chip);
    if (look_.icon) {
      gfx::ScopedCanvas at(canvas);
      canvas->Translate(gfx::Vector2d(kIconInset, kIconInset));
      gfx::PaintVectorIcon(canvas, *look_.icon, kIconSize, look_.ink);
    } else if (!initial_.empty() && (!repeats_initial_ || open_ < 1)) {
      canvas->DrawStringRectWithFlags(
          initial_, name_font_,
          repeats_initial_ ? Faded(look_.ink, 1 - 2 * open_) : look_.ink,
          gfx::Rect(base::ClampRound(initial_x_), 0, 2 * kSize, kSize),
          gfx::Canvas::TEXT_ALIGN_LEFT | kTextFlags);
    }
    if (open_ > 0) {
      const SkColor ink =
          Faded(look_.ink, repeats_initial_ ? 2 * open_ - 1 : open_);
      canvas->DrawStringRectWithFlags(
          text_, name_font_, ink,
          gfx::Rect(base::ClampRound(text_x_), 0,
                    base::ClampCeil(text_end_ - text_x_) + 1, kSize),
          gfx::Canvas::TEXT_ALIGN_LEFT | kTextFlags);
      if (look_.shared) {
        gfx::ScopedCanvas at(canvas);
        canvas->Translate(gfx::Vector2d(
            base::ClampRound(text_end_) + kMarkGap, (kSize - kSharedSize) / 2));
        gfx::PaintVectorIcon(canvas, *look_.shared, kSharedSize, ink);
      }
    }
    if (look_.dot) {
      const float after = text_end_ +
                          (look_.shared ? kMarkGap + kSharedSize : 0) +
                          kMarkGap + kDotSize / 2.0f;
      flags.setColor(look_.ink);
      canvas->DrawCircle(gfx::PointF(Between(kSize - 6, after, open_),
                                     Between(6, kSize / 2.0f, open_)),
                         kDotSize / 2.0f, flags);
    }
  }

  const float closed = static_cast<float>(closed_.GetCurrentValue());
  if (closed > 0) {
    const float right = chip_width + Between(kOverhang, -kCountInset, open_);
    const float bottom = kSize + Between(kOverhang, -kCountInset, open_);
    const int width = CountWidth();
    const gfx::RectF count(right - width, bottom - kCountHeight, width,
                           kCountHeight);
    flags.setColor(Faded(look_.count_fill, closed));
    canvas->DrawRoundRect(count, kCountHeight / 2.0f, flags);
    canvas->DrawStringRectWithFlags(
        base::NumberToString16(ShownTabs()), count_font_,
        Faded(look_.count_ink, closed), gfx::ToRoundedRect(count),
        gfx::Canvas::TEXT_ALIGN_CENTER | kTextFlags);
  }
}

gfx::Rect GroupChip::GetAnchorBoundsInScreen() const {
  gfx::Rect bounds = GetBoundsInScreen();
  if (is_square()) {
    bounds.set_x(bounds.x() - kX);
    bounds.set_width(column_width_);
  }
  bounds.set_height(kSize);
  return bounds;
}

void GroupChip::AnimationProgressed(const gfx::Animation* animation) {
  if (animation == &swelling_) {
    swell_ = gfx::Tween::FloatValueBetween(
        gfx::Tween::CalculateValue(swell_tween_, animation->GetCurrentValue()),
        swell_from_, swell_to_);
    if (swell_changed_) {
      swell_changed_.Run();
    }
    return;
  }
  SchedulePaint();
}

void GroupChip::AnimationEnded(const gfx::Animation* animation) {
  AnimationProgressed(animation);
}

BEGIN_METADATA(GroupChip)
END_METADATA

}  // namespace elvind::tabs

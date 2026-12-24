// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// How a group of tabs shows in the column of vertical tabs (ADR 12). In a
// column of icons it is a square in the colour of the group, with the first
// letter of its name or its icon. While the column opens the square widens: the
// letter stays where it is and the rest of the name comes in after it. A closed
// group has the number of its tabs, on the corner of the square, and inside it
// at the end once it is wide.
//
// The chip only paints: TabGroupHeaderView has it as a child, and still takes
// the clicks, the drags, the focus and the accessible name.

#ifndef ELVIND_TABS_GROUP_CHIP_H_
#define ELVIND_TABS_GROUP_CHIP_H_

#include <string>

#include "base/feature_list.h"
#include "base/memory/raw_ptr.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/slide_animation.h"
#include "ui/gfx/font_list.h"
#include "ui/views/view.h"

namespace gfx {
struct VectorIcon;
}

namespace elvind::tabs {

BASE_DECLARE_FEATURE(kElvindVerticalGroupChips);

class GroupChip : public views::View, public gfx::AnimationDelegate {
  METADATA_HEADER(GroupChip, views::View)

 public:
  // In DIPs. The left of the chip in the column: its middle is on the axis of
  // the icons of the tabs.
  static constexpr int kX = 14;
  static constexpr int kSize = 28;
  static constexpr int kCornerRadius = 8;
  // How far the number of tabs goes over the corner of the square.
  static constexpr int kOverhang = 6;

  struct Look {
    std::u16string name;
    // Null: the first letter of the name.
    raw_ptr<const gfx::VectorIcon> icon = nullptr;
    // The mark of a shared group, or null.
    raw_ptr<const gfx::VectorIcon> shared = nullptr;
    // A tab of the closed group asks for attention.
    bool dot = false;
    int tabs = 0;
    SkColor fill = SK_ColorBLACK;
    SkColor ink = SK_ColorWHITE;
    SkColor count_fill = SK_ColorWHITE;
    SkColor count_ink = SK_ColorBLACK;
  };

  GroupChip();
  GroupChip(const GroupChip&) = delete;
  GroupChip& operator=(const GroupChip&) = delete;
  ~GroupChip() override;

  void SetLook(const Look& look);
  void SetClosed(bool closed, bool animate);
  // `open` goes from 0, the square, to 1, the whole name, no wider than
  // `max_width`. `column_width` is the width of the column now.
  void SetOpen(float open, int max_width, int column_width);

  // The width of the coloured shape now, and once the column is open.
  float CurrentWidth() const;
  int OpenWidth() const;
  bool is_square() const { return open_ == 0; }

  // views::View:
  void OnPaint(gfx::Canvas* canvas) override;
  // The bubble of the square opens beside the column, not over its tabs.
  gfx::Rect GetAnchorBoundsInScreen() const override;

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override;
  void AnimationEnded(const gfx::Animation* animation) override;

 private:
  int CountWidth() const;
  float WidthWhenOpen(bool closed) const;
  // Cuts the name to the room it has.
  void UpdateText();

  Look look_;
  const gfx::FontList name_font_;
  const gfx::FontList count_font_;
  gfx::SlideAnimation closed_{this};
  bool is_closed_ = false;
  float open_ = 1;
  int max_width_ = 0;
  int column_width_ = 0;

  // The letter stays put; `text_` starts at `text_x_`.
  std::u16string initial_;
  float initial_x_ = 0;
  // Whether `text_` repeats the letter, that then has to go (a name written
  // from right to left).
  bool repeats_initial_ = false;
  std::u16string text_;
  float text_x_ = 0;
  float text_end_ = 0;
};

}  // namespace elvind::tabs

#endif  // ELVIND_TABS_GROUP_CHIP_H_

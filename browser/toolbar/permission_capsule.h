// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The violet capsule next to the padlock with the site's permissions (ADR 10,
// section 4). Two icons are shown (more when more are in use), the rest is
// counted in "+N"; they slide to their new place when their order changes.
// The capsule widens with a label ("Camera blocked") and shrinks back.

#ifndef ELVIND_TOOLBAR_PERMISSION_CAPSULE_H_
#define ELVIND_TOOLBAR_PERMISSION_CAPSULE_H_

#include <map>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/timer/timer.h"
#include "components/content_settings/core/common/content_settings_types.h"
#include "elvind/toolbar/permission_capsule_model.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/linear_animation.h"
#include "ui/gfx/animation/slide_animation.h"
#include "ui/gfx/font_list.h"
#include "ui/views/view.h"

namespace elvind::toolbar {

class PermissionCapsule : public views::View, public gfx::AnimationDelegate {
  METADATA_HEADER(PermissionCapsule, views::View)

 public:
  using Entry = PermissionCapsuleModel::Entry;
  // Runs with the permissions under the mouse: one for an icon, all the hidden
  // ones for "+N".
  using PressedCallback =
      base::RepeatingCallback<void(const std::vector<ContentSettingsType>&)>;

  static constexpr int kHeight = 24;

  explicit PermissionCapsule(PressedCallback pressed);
  PermissionCapsule(const PermissionCapsule&) = delete;
  PermissionCapsule& operator=(const PermissionCapsule&) = delete;
  ~PermissionCapsule() override;

  // Not `animate`: the capsule of another tab.
  void SetEntries(std::vector<Entry> entries, bool animate);

  // While the list of the permissions is open the label says how many.
  void SetListOpen(bool open);

  // Whether the request chip is in front, in the same capsule: whoever draws
  // it also draws the background of this view.
  void SetJoined(bool joined);

  // The color of the capsule on the address bar.
  SkColor GetCapsuleColor() const;

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override;
  void OnPaint(gfx::Canvas* canvas) override;
  void OnThemeChanged() override;
  bool OnMousePressed(const ui::MouseEvent& event) override;
  void OnMouseReleased(const ui::MouseEvent& event) override;
  void OnMouseEntered(const ui::MouseEvent& event) override;
  void OnMouseExited(const ui::MouseEvent& event) override;
  bool OnKeyPressed(const ui::KeyEvent& event) override;
  std::u16string GetRenderedTooltipText(const gfx::Point& p) const override;

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override;
  void AnimationEnded(const gfx::Animation* animation) override;

 private:
  // One icon, or "+N" (`more`).
  struct Cell {
    ContentSettingsType type = ContentSettingsType::DEFAULT;
    raw_ptr<const gfx::VectorIcon> icon = nullptr;
    bool blocked = false;
    bool in_use = false;
    bool system_off = false;
    int more = 0;
    float x = 0;
    float width = 0;
    float opacity = 1;
    float scale = 1;

    bool SameAs(const Cell& other) const {
      return type == other.type && (more > 0) == (other.more > 0);
    }
  };

  // Where the cells are now, half way through an animation or at rest.
  std::vector<Cell> CurrentCells() const;
  float CurrentIconsWidth() const;
  float CurrentOpacity() const;
  float LabelWidth() const;
  // Milliseconds since the last change began.
  double Elapsed() const;

  void ShowLabel(const std::u16string& text);
  void HideLabel();
  void UpdateDots();
  void Changed();
  // The entries under the point `x`, or all of them.
  std::vector<const Entry*> EntriesAt(int x) const;

  PressedCallback pressed_;
  std::vector<Entry> entries_;
  // How many of the first `entries_` have their icon.
  size_t shown_ = 0;

  std::vector<Cell> from_;
  std::vector<Cell> to_;
  float from_width_ = 0;
  float to_width_ = 0;
  float from_opacity_ = 0;
  float to_opacity_ = 0;
  // The icons that leave go first, the others move after this pause.
  double hold_ = 0;
  gfx::LinearAnimation move_;

  std::u16string label_;
  // The permission the notice in the label is about.
  ContentSettingsType notice_type_ = ContentSettingsType::DEFAULT;
  float label_text_width_ = 0;
  gfx::SlideAnimation label_slide_{this};
  base::OneShotTimer label_timer_;
  bool list_open_ = false;
  bool pressed_while_open_ = false;

  bool joined_ = false;
  bool hovered_ = false;
  gfx::FontList label_font_;
  gfx::FontList more_font_;
  // The small dots of what is in use, each with its slow fade.
  std::map<ContentSettingsType, raw_ptr<views::View>> dots_;
};

}  // namespace elvind::toolbar

#endif  // ELVIND_TOOLBAR_PERMISSION_CAPSULE_H_

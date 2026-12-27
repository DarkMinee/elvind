// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The sections of the side panel (bookmarks, history...), side by side in its
// header in place of the title (ADR 10, "Side panel: si srotola"). An Elio
// underline glides under the chosen one while the old content folds up.

#ifndef ELVIND_TOOLBAR_SIDE_PANEL_SECTIONS_H_
#define ELVIND_TOOLBAR_SIDE_PANEL_SECTIONS_H_

#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/slide_animation.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/views/view.h"

namespace elvind::toolbar {

class SidePanelSections : public views::View, public gfx::AnimationDelegate {
  METADATA_HEADER(SidePanelSections, views::View)

 public:
  struct Section {
    int id;
    std::u16string name;
    // The full name, for the tooltip and screen readers.
    std::u16string full_name;
  };

  // `chosen` runs with the id of the section that was clicked.
  SidePanelSections(const std::vector<Section>& sections,
                    int selected,
                    base::RepeatingCallback<void(int)> chosen);
  SidePanelSections(const SidePanelSections&) = delete;
  SidePanelSections& operator=(const SidePanelSections&) = delete;
  ~SidePanelSections() override;

  // The one inside `root` (the side panel), if it shows its sections now.
  static SidePanelSections* In(views::View* root);

  // The underline glides under the section `id`, if it is one of these.
  void Select(int id);

  // 1 if `id` is to the right of the section selected (or, if it is that one,
  // of the section selected before it), else -1.
  int DirectionTo(int id) const;

  // This row takes the place of `old`: its underline ends the same movement.
  void ContinueFrom(const SidePanelSections& old);

  // views::View:
  void OnPaint(gfx::Canvas* canvas) override;
  void OnThemeChanged() override;

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override;
  void AnimationEnded(const gfx::Animation* animation) override;

 private:
  void OnPressed(int id);
  void UpdateColors();
  gfx::RectF UnderlineFor(int index) const;
  gfx::RectF CurrentUnderline() const;

  std::vector<int> ids_;
  int selected_ = 0;
  // The one selected before it.
  int previous_ = 0;
  base::RepeatingCallback<void(int)> chosen_;
  // Where the underline started from.
  gfx::RectF from_;
  gfx::SlideAnimation glide_{this};
};

}  // namespace elvind::toolbar

#endif  // ELVIND_TOOLBAR_SIDE_PANEL_SECTIONS_H_

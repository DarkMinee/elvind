// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// "Si ripiega e si srotola" (ADR 10, "Tabs move to the side"): when the tabs
// go from the row to the column, the row folds into its first tab, the column
// opens, and its items unroll from the top one after the other; the other way
// round it is the reverse. Preview: docs/motion/tab-layout-switch.html.
//
// The window takes its new layout at once. Pictures of the items of the two
// strips move over it, each in a layer of its own, while the real strips stay
// hidden; the layout of the window only asks how much of the column is open.
// Switching again on the way plays the same pictures backwards.

#ifndef ELVIND_TABS_LAYOUT_SWITCH_H_
#define ELVIND_TABS_LAYOUT_SWITCH_H_

#include <memory>
#include <vector>

#include "base/functional/callback.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/slide_animation.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/view_tracker.h"

namespace ui {
class Layer;
}  // namespace ui

namespace views {
class View;
}  // namespace views

namespace elvind::tabs {

class LayoutSwitch : public gfx::AnimationDelegate {
 public:
  struct Client {
    // Lays out the window again; the column is open by `open()`.
    base::RepeatingClosure relayout;
    // Hides the real strips, or shows them again.
    base::RepeatingCallback<void(bool)> hide_strips;
    // Changes when a tab comes, goes or becomes the active one: the pictures
    // are then old, and the switch ends.
    base::RepeatingCallback<int()> tabs_state;
  };

  // Call before the strips change: `from` is the one that goes. Null if the
  // change has to be immediate.
  static std::unique_ptr<LayoutSwitch> Start(views::View* from,
                                             bool to_vertical,
                                             Client client);

  LayoutSwitch(const LayoutSwitch&) = delete;
  LayoutSwitch& operator=(const LayoutSwitch&) = delete;
  ~LayoutSwitch() override;

  // Call after the strips have changed: `to` is the one with the tabs now.
  // Also when the direction changes on the way.
  void Arrive(views::View* to, bool vertical);

  // Whether the window is still between the two layouts.
  bool active() const { return active_; }
  // How much of the column is open, from 0 to 1.
  double open() const { return open_; }
  // The same for the size of the page, which changes step by step together with
  // the column: in one go what is centred in the page would jump. It differs
  // only while the layout at the end of the way is being measured, which the
  // page must not notice.
  double open_for_page() const { return open_for_page_; }
  // Whether the row may still become another one at once: it is on its way in,
  // but nothing of it is seen and its pictures are not taken yet.
  bool row_can_change() const {
    return !to_vertical_ && !retaken_ && open_ == 1;
  }
  // The width of the column when it is all open.
  int column_width() const { return column_width_; }

 private:
  class Piece;
  struct Side {
    Side();
    ~Side();
    // In the order in which they move.
    std::vector<std::unique_ptr<Piece>> items;
    std::vector<std::unique_ptr<Piece>> lines;
    // Where the strip is once the switch is over, in the window.
    gfx::Rect region;
  };

  LayoutSwitch(bool to_vertical, Client client);

  // Takes the pictures of what is seen of `strip`.
  void Capture(views::View* strip, Side& side);
  void Update();
  void Finish();

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override;
  void AnimationEnded(const gfx::Animation* animation) override;

  // The direction it started with: going back is the same in reverse.
  const bool to_vertical_;
  Client client_;
  bool active_ = true;
  double open_ = 0;
  double open_for_page_ = 0;
  int column_width_ = 0;
  int tabs_state_ = 0;
  // In milliseconds.
  double duration_ = 0;
  double stagger_ = 0;
  // The pictures of the column are taken again when they are first needed: by
  // then its icons and its scroll position are ready.
  bool retaken_ = false;
  views::ViewTracker to_;
  // Over everything else in the window, as large as the window.
  std::unique_ptr<::ui::Layer> stage_;
  Side from_side_;
  Side to_side_;
  gfx::SlideAnimation clock_{this};
};

}  // namespace elvind::tabs

#endif  // ELVIND_TABS_LAYOUT_SWITCH_H_

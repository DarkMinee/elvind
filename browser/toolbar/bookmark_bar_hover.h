// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The bookmarks bar that shows only under the mouse: it comes down when the
// pointer stays for a moment on the top row, and goes back up shortly after
// the pointer has left both the row and the bar.

#ifndef ELVIND_TOOLBAR_BOOKMARK_BAR_HOVER_H_
#define ELVIND_TOOLBAR_BOOKMARK_BAR_HOVER_H_

#include <memory>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/timer/timer.h"
#include "ui/events/event_observer.h"
#include "ui/gfx/geometry/point.h"

namespace views {
class EventMonitor;
class Widget;
}  // namespace views

namespace elvind::toolbar {

class BookmarkBarHover : public ui::EventObserver {
 public:
  class Delegate {
   public:
    // Whether the bar is the kind that shows under the mouse.
    virtual bool ElvindHoverEnabled() = 0;
    // Whether the pointer at `point`, in screen coordinates, opens the bar and
    // keeps it open.
    virtual bool ElvindHoverContains(const gfx::Point& point) = 0;
    // Whether something hangs from the bar (a menu): it waits.
    virtual bool ElvindHoverBusy() = 0;
    virtual void ElvindSetHoverShown(bool shown) = 0;

   protected:
    virtual ~Delegate() = default;
  };

  BookmarkBarHover(views::Widget* widget, Delegate* delegate);
  BookmarkBarHover(const BookmarkBarHover&) = delete;
  BookmarkBarHover& operator=(const BookmarkBarHover&) = delete;
  ~BookmarkBarHover() override;

  // ui::EventObserver:
  void OnEvent(const ui::Event& event) override;

 private:
  void SetInside(bool inside);
  void Open();
  void Close();

  const raw_ptr<Delegate> delegate_;
  bool inside_ = false;
  bool shown_ = false;
  base::OneShotTimer timer_;
  std::unique_ptr<views::EventMonitor> monitor_;
};

}  // namespace elvind::toolbar

#endif  // ELVIND_TOOLBAR_BOOKMARK_BAR_HOVER_H_

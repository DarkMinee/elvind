// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/toolbar/bookmark_bar_hover.h"

#include "base/location.h"
#include "ui/events/event.h"
#include "ui/gfx/geometry/point_conversions.h"
#include "ui/views/event_monitor.h"
#include "ui/views/widget/widget.h"

namespace elvind::toolbar {

namespace {
// On the way to something else the pointer does not open it.
constexpr base::TimeDelta kOpenDelay = base::Milliseconds(160);
constexpr base::TimeDelta kCloseDelay = base::Milliseconds(420);
}  // namespace

BookmarkBarHover::BookmarkBarHover(views::Widget* widget, Delegate* delegate)
    : delegate_(delegate),
      monitor_(views::EventMonitor::CreateWindowMonitor(
          this,
          widget->GetNativeWindow(),
          {ui::EventType::kMouseMoved, ui::EventType::kMouseDragged,
           ui::EventType::kMouseExited})) {}

BookmarkBarHover::~BookmarkBarHover() = default;

void BookmarkBarHover::OnEvent(const ui::Event& event) {
  if (!shown_ && !delegate_->ElvindHoverEnabled()) {
    inside_ = false;
    timer_.Stop();
    return;
  }
  if (!event.IsLocatedEvent()) {
    return;
  }
  // A monitor gets the root location already in screen coordinates.
  const gfx::Point point =
      gfx::ToFlooredPoint(event.AsLocatedEvent()->root_location_f());
  // Leaving the page for the row above is not leaving the window.
  SetInside(delegate_->ElvindHoverArea().Contains(point));
}

void BookmarkBarHover::SetInside(bool inside) {
  if (inside == inside_) {
    return;
  }
  inside_ = inside;
  if (inside == shown_) {
    timer_.Stop();
  } else if (inside) {
    timer_.Start(FROM_HERE, kOpenDelay, this, &BookmarkBarHover::Open);
  } else {
    timer_.Start(FROM_HERE, kCloseDelay, this, &BookmarkBarHover::Close);
  }
}

void BookmarkBarHover::Open() {
  if (!delegate_->ElvindHoverEnabled()) {
    inside_ = false;
    return;
  }
  shown_ = true;
  delegate_->ElvindSetHoverShown(true);
}

void BookmarkBarHover::Close() {
  if (delegate_->ElvindHoverBusy()) {
    timer_.Start(FROM_HERE, kCloseDelay, this, &BookmarkBarHover::Close);
    return;
  }
  shown_ = false;
  delegate_->ElvindSetHoverShown(false);
}

}  // namespace elvind::toolbar

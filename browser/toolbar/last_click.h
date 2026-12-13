// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Where the mouse was last pressed on a browser window: a download may start
// some time after the click that asked for it, when the pointer is elsewhere.

#ifndef ELVIND_TOOLBAR_LAST_CLICK_H_
#define ELVIND_TOOLBAR_LAST_CLICK_H_

#include <optional>

#include "ui/gfx/geometry/point.h"
#include "ui/gfx/native_ui_types.h"

namespace elvind {

// Starts looking (once per process; more calls do nothing).
void WatchClicks();

// The point, in screen coordinates, of the last press on the window that
// contains `window`. None if it was more than two minutes ago, or if a key
// that activates links was pressed after it.
std::optional<gfx::Point> GetLastClick(gfx::NativeWindow window);

}  // namespace elvind

#endif  // ELVIND_TOOLBAR_LAST_CLICK_H_

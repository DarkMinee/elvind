// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef ELVIND_STARTUP_BACKGROUND_START_PREFS_H_
#define ELVIND_STARTUP_BACKGROUND_START_PREFS_H_

namespace elvind::startup {

// Local State: start with Windows, without a window, and stay in memory when
// the last window closes (ADR 15). Off by default.
inline constexpr char kStartWithWindowsPref[] =
    "elvind.startup.start_with_windows";

}  // namespace elvind::startup

#endif  // ELVIND_STARTUP_BACKGROUND_START_PREFS_H_

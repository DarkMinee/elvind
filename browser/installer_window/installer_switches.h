// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef ELVIND_INSTALLER_WINDOW_INSTALLER_SWITCHES_H_
#define ELVIND_INSTALLER_WINDOW_INSTALLER_SWITCHES_H_

namespace elvind::installer_window {

// Makes setup.exe show the installer's window. mini_installer.cc spells it
// again, as it can't include anything.
inline constexpr char kWindowSwitch[] = "elvind-window";

// The window that a setup.exe at work tells which stage it is at.
inline constexpr char kProgressWindowSwitch[] = "elvind-progress-window";

// In the "distribution" part of --installerdata, next to Chromium's
// do_not_create_desktop_shortcut and do_not_create_taskbar_shortcut.
inline constexpr char kDoNotCreateStartMenuShortcut[] =
    "do_not_create_start_menu_shortcut";

}  // namespace elvind::installer_window

#endif  // ELVIND_INSTALLER_WINDOW_INSTALLER_SWITCHES_H_

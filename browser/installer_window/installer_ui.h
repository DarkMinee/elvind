// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef ELVIND_INSTALLER_WINDOW_INSTALLER_UI_H_
#define ELVIND_INSTALLER_WINDOW_INSTALLER_UI_H_

namespace base {
class CommandLine;
}

namespace elvind::installer_window {

// Shows the installer's window and installs Elvind with the person's choices.
// Runs in the setup.exe that the installer starts, with kWindowSwitch, when it
// is opened with a double click. Returns the installer's exit code.
int ShowInstallerWindow(const base::CommandLine& command_line);

}  // namespace elvind::installer_window

#endif  // ELVIND_INSTALLER_WINDOW_INSTALLER_UI_H_

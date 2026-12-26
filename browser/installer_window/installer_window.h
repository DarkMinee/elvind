// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef ELVIND_INSTALLER_WINDOW_INSTALLER_WINDOW_H_
#define ELVIND_INSTALLER_WINDOW_INSTALLER_WINDOW_H_

#include <windows.h>

#include <memory>
#include <string>

namespace elvind::installer_window {

// What the person chooses in the window.
struct Choices {
  bool all_users = false;
  // Where Elvind goes, always ending in "Elvind". Empty: the default folder.
  std::wstring folder;
  bool desktop = true;
  bool start_menu = true;
  bool taskbar = true;
  bool open_when_done = true;
  bool start_with_windows = false;
  bool update_automatically = true;
  // Index in kStrings, or -1 for the language of Windows.
  int language = -1;
};

// How an installation ended.
enum class Result { kSuccess, kCancelled, kInUse, kNewerVersion, kBusy, kFailed };

// The message the running setup.exe posts to the window at each stage. wParam
// is an installer::InstallerStage.
inline constexpr UINT kStageMessage = WM_APP + 1;

// What the window needs from the rest of the installer. It is an interface so
// that the window can be tried without installing anything.
class Delegate {
 public:
  virtual ~Delegate() = default;

  // Starts the installation. Returns the process to wait for, which the window
  // closes, or null with `result` set.
  virtual HANDLE StartInstall(HWND window,
                              const Choices& choices,
                              Result* result) = 0;
  // Turns the exit code of that process into a result.
  virtual Result GetResult(DWORD exit_code) = 0;
  // Turns a folder chosen by the person into the one Elvind goes in; empty if
  // it can't be installed there.
  virtual std::wstring CheckFolder(const std::wstring& folder) = 0;
  virtual void OpenElvind() = 0;
  // Starts Elvind without windows, for who has it start with Windows but not
  // open now: it is Elvind that registers itself with Windows.
  virtual void StartElvindInBackground() = 0;
};

struct Setup {
  Choices choices;
  // Elvind is already on this PC: the window only offers to update it.
  bool update = false;
  std::wstring version;
  std::wstring user_folder;       // The default one, for this user.
  std::wstring all_users_folder;  // The one for everyone.
  std::wstring windows_locale;    // Such as "it-IT".
};

// Shows the window and returns when it closes: the exit code for the
// installer, 0 if Elvind was installed.
int RunInstallerWindow(HINSTANCE instance,
                       const Setup& setup,
                       Delegate* delegate);

}  // namespace elvind::installer_window

#endif  // ELVIND_INSTALLER_WINDOW_INSTALLER_WINDOW_H_

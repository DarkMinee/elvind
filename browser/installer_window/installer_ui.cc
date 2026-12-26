// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/installer_window/installer_ui.h"

#include <windows.h>

#include <shellapi.h>
#include <stdint.h>

#include <array>
#include <optional>
#include <string>
#include <utility>

#include "base/base_paths.h"
#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/important_file_writer.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/logging.h"
#include "base/path_service.h"
#include "base/process/launch.h"
#include "base/process/process.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#include "base/win/dark_mode_support.h"
#include "base/win/scoped_com_initializer.h"
#include "chrome/common/chrome_constants.h"
#include "chrome/common/chrome_paths.h"
#include "chrome/common/chrome_switches.h"
#include "chrome/install_static/install_util.h"
#include "chrome/installer/setup/launch_chrome.h"
#include "chrome/installer/util/helper.h"
#include "chrome/installer/util/initial_preferences_constants.h"
#include "chrome/installer/util/util_constants.h"
#include "elvind/installer_window/installer_strings.h"
#include "elvind/installer_window/installer_switches.h"
#include "elvind/installer_window/installer_window.h"

namespace elvind::installer_window {

namespace {

// Preferences of the browser (Local State) that the window sets: those of
// browser/updater/updater.h and browser/startup/background_start_prefs.h, and
// Chromium's language::prefs::kApplicationLocale.
constexpr char kUpdatePref[] = "elvind.updater.enabled";
constexpr char kStartWithWindowsPref[] = "elvind.startup.start_with_windows";
constexpr char kLanguagePref[] = "intl.app_locale";

base::FilePath GetLocalStatePath() {
  base::FilePath user_data;
  if (!base::PathService::Get(chrome::DIR_USER_DATA, &user_data)) {
    return {};
  }
  return user_data.Append(FILE_PATH_LITERAL("Local State"));
}

// The Local State of an Elvind that was here before, empty if there is none.
// No value: there is a file but it can't be read, so it must not be replaced.
std::optional<base::DictValue> ReadLocalState() {
  const base::FilePath path = GetLocalStatePath();
  if (path.empty()) {
    return std::nullopt;
  }
  if (!base::PathExists(path)) {
    return base::DictValue();
  }
  std::string contents;
  if (!base::ReadFileToString(path, &contents)) {
    return std::nullopt;
  }
  return base::JSONReader::ReadDict(contents,
                                    base::JSON_PARSE_CHROMIUM_EXTENSIONS);
}

void ReadBrowserChoices(Choices& choices) {
  const std::optional<base::DictValue> state = ReadLocalState();
  if (!state) {
    return;
  }
  choices.update_automatically =
      state->FindBoolByDottedPath(kUpdatePref).value_or(true);
  choices.start_with_windows =
      state->FindBoolByDottedPath(kStartWithWindowsPref).value_or(false);
  if (const std::string* locale =
          state->FindStringByDottedPath(kLanguagePref)) {
    const std::wstring wide = base::UTF8ToWide(*locale);
    for (size_t i = 0; i < kStrings.size(); ++i) {
      if (wide == kStrings[i].locale) {
        choices.language = static_cast<int>(i);
      }
    }
  }
}

// Writes the choices that are browser settings where the browser reads them,
// but only those that differ from what it would do anyway.
void WriteBrowserChoices(const Choices& initial, const Choices& choices) {
  if (choices.update_automatically == initial.update_automatically &&
      choices.start_with_windows == initial.start_with_windows &&
      choices.language == initial.language) {
    return;
  }
  std::optional<base::DictValue> state = ReadLocalState();
  if (!state) {
    LOG(ERROR) << "Local State can't be read, choices not saved.";
    return;
  }
  state->SetByDottedPath(kUpdatePref, choices.update_automatically);
  state->SetByDottedPath(kStartWithWindowsPref, choices.start_with_windows);
  if (choices.language < 0) {
    state->RemoveByDottedPath(kLanguagePref);
  } else {
    state->SetByDottedPath(
        kLanguagePref,
        base::WideToUTF8(
            kStrings[static_cast<size_t>(choices.language)].locale));
  }
  const base::FilePath path = GetLocalStatePath();
  const std::optional<std::string> json = base::WriteJson(*state);
  if (!json || !base::CreateDirectory(path.DirName()) ||
      !base::ImportantFileWriter::WriteFileAtomically(path, *json)) {
    LOG(ERROR) << "Choices not saved in " << path.value();
  }
}

// The icons not wanted, in the file setup.exe takes with --installerdata and
// then deletes. Empty if they are all wanted.
base::FilePath WriteInstallerData(const Choices& choices) {
  base::DictValue distribution;
  if (!choices.desktop) {
    distribution.Set(installer::initial_preferences::kDoNotCreateDesktopShortcut,
                     true);
  }
  if (!choices.start_menu) {
    distribution.Set(kDoNotCreateStartMenuShortcut, true);
  }
  if (!choices.taskbar) {
    distribution.Set(installer::initial_preferences::kDoNotCreateTaskbarShortcut,
                     true);
  }
  if (distribution.empty()) {
    return {};
  }
  base::DictValue data;
  data.Set(installer::initial_preferences::kDistroDict,
           std::move(distribution));
  const std::optional<std::string> json = base::WriteJson(data);
  base::FilePath path;
  if (!json || !base::CreateTemporaryFile(&path) ||
      !base::WriteFile(path, *json)) {
    LOG(ERROR) << "The choice of the icons can't be written.";
    return {};
  }
  return path;
}

bool IsInFolder(const base::FilePath& path, int key) {
  base::FilePath folder;
  return base::PathService::Get(key, &folder) &&
         (base::FilePath::CompareEqualIgnoreCase(path.value(),
                                                 folder.value()) ||
          folder.IsParent(path));
}

class InstallerDelegate : public Delegate {
 public:
  InstallerDelegate(base::FilePath installer, const Choices& initial)
      : installer_(std::move(installer)), initial_(initial) {}

  // The installer runs itself again, without a window of its own.
  HANDLE StartInstall(HWND window,
                      const Choices& choices,
                      Result* result) override {
    all_users_ = choices.all_users;
    base::CommandLine command(installer_);
    command.AppendSwitch(installer::switches::kDoNotLaunchChrome);
    command.AppendSwitchASCII(
        kProgressWindowSwitch,
        base::NumberToString(reinterpret_cast<uintptr_t>(window)));
    if (!choices.all_users && !choices.folder.empty()) {
      command.AppendSwitchPath(installer::switches::kElvindInstallDir,
                               base::FilePath(choices.folder));
    }
    const base::FilePath data = WriteInstallerData(choices);
    if (!data.empty()) {
      command.AppendSwitchPath(installer::switches::kInstallerData, data);
    }

    HANDLE process = nullptr;
    DWORD error = ERROR_SUCCESS;
    if (choices.all_users) {
      command.AppendSwitch(installer::switches::kSystemLevel);
      const std::wstring arguments = command.GetArgumentsString();
      SHELLEXECUTEINFOW info = {};
      info.cbSize = sizeof(info);
      info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
      info.hwnd = window;
      info.lpVerb = L"runas";
      info.lpFile = installer_.value().c_str();
      info.lpParameters = arguments.c_str();
      info.nShow = SW_SHOWNORMAL;
      if (::ShellExecuteExW(&info)) {
        process = info.hProcess;
      } else {
        error = ::GetLastError();
      }
    } else {
      const base::Process launched =
          base::LaunchProcess(command, base::LaunchOptions());
      if (!launched.IsValid() ||
          !::DuplicateHandle(::GetCurrentProcess(), launched.Handle(),
                             ::GetCurrentProcess(), &process, 0, FALSE,
                             DUPLICATE_SAME_ACCESS)) {
        error = ::GetLastError();
      }
    }
    if (!process) {
      if (!data.empty()) {
        base::DeleteFile(data);
      }
      *result = error == ERROR_CANCELLED ? Result::kCancelled : Result::kFailed;
      ::SetLastError(error);
      return nullptr;
    }
    WriteBrowserChoices(initial_, choices);
    // The next attempt, if this one fails, compares with what is now saved.
    initial_ = choices;
    return process;
  }

  Result GetResult(DWORD exit_code) override {
    switch (exit_code) {
      case 0:  // Installed, repaired or updated.
        return Result::kSuccess;
      case installer::SAME_VERSION_REPAIR_FAILED:
      case installer::INSTALL_DIR_IN_USE:
        return Result::kInUse;
      case installer::HIGHER_VERSION_EXISTS:
        return Result::kNewerVersion;
      case installer::SETUP_SINGLETON_ACQUISITION_FAILED:
        return Result::kBusy;
      default:
        return Result::kFailed;
    }
  }

  // For this user only Elvind goes on a disk of this PC with permissions (the
  // sandbox needs them), where the user can write, and outside Program Files,
  // as Chromium takes an installation there for one made for everyone.
  std::wstring CheckFolder(const std::wstring& folder) override {
    // The rest of the path, down to the longest file name, needs its room.
    constexpr size_t kMaxLength = 110;
    const base::FilePath path(folder);
    if (!path.IsAbsolute() || path.IsNetwork() || folder.size() > kMaxLength ||
        IsInFolder(path, base::DIR_PROGRAM_FILES) ||
        IsInFolder(path, base::DIR_PROGRAM_FILESX86) ||
        IsInFolder(path, base::DIR_PROGRAM_FILES6432) ||
        IsInFolder(path, base::DIR_WINDOWS)) {
      return {};
    }
    std::array<wchar_t, MAX_PATH> volume = {};
    DWORD flags = 0;
    if (!::GetVolumePathNameW(folder.c_str(), volume.data(), MAX_PATH) ||
        ::GetDriveTypeW(volume.data()) != DRIVE_FIXED ||
        !::GetVolumeInformationW(volume.data(), nullptr, 0, nullptr, nullptr,
                                 &flags, nullptr, 0) ||
        !(flags & FILE_PERSISTENT_ACLS)) {
      return {};
    }
    base::FilePath probe;
    if (!base::CreateTemporaryDirInDir(path, FILE_PATH_LITERAL("elv"),
                                       &probe)) {
      return {};
    }
    base::DeleteFile(probe);
    const std::wstring product = install_static::GetChromeInstallSubDirectory();
    return base::FilePath::CompareEqualIgnoreCase(path.BaseName().value(),
                                                  product)
               ? path.value()
               : path.Append(product).value();
  }

  void OpenElvind() override {
    ::AllowSetForegroundWindow(ASFW_ANY);
    installer::LaunchChromeBrowser(
        installer::GetInstalledDirectory(/*system_install=*/all_users_));
  }

  void StartElvindInBackground() override {
    base::CommandLine command(
        installer::GetInstalledDirectory(/*system_install=*/all_users_)
            .Append(installer::kChromeExe));
    command.AppendSwitch(switches::kNoStartupWindow);
    if (!base::LaunchProcess(command, base::LaunchOptions()).IsValid()) {
      PLOG(ERROR) << "Elvind can't be started in the background.";
    }
  }

 private:
  const base::FilePath installer_;
  Choices initial_;
  bool all_users_ = false;
};

}  // namespace

int ShowInstallerWindow(const base::CommandLine& command_line) {
  const base::FilePath installer =
      command_line.GetSwitchValuePath(installer::switches::kMiniInstallerPath);
  if (installer.empty()) {
    return installer::INVALID_STATE_FOR_OPTION;
  }
  base::win::ScopedCOMInitializer com;
  ::SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  // The menu of the languages is Windows' own: dark with the dark theme too.
  base::win::AllowDarkModeForApp(true);

  Setup setup;
  // An Elvind already here is updated where it is, with no options.
  const base::FilePath for_user =
      installer::GetInstalledDirectory(/*system_install=*/false);
  const base::FilePath for_everyone =
      installer::GetInstalledDirectory(/*system_install=*/true);
  setup.update = !for_user.empty() || !for_everyone.empty();
  setup.choices.all_users = for_user.empty() && !for_everyone.empty();
  setup.user_folder =
      (for_user.empty() ? installer::GetDefaultChromeInstallPath(false)
                        : for_user)
          .DirName()
          .value();
  setup.all_users_folder =
      (for_everyone.empty() ? installer::GetDefaultChromeInstallPath(true)
                            : for_everyone)
          .DirName()
          .value();
  // Only the first number, the one people know.
  const std::string version = chrome::kChromeVersion;
  setup.version = base::UTF8ToWide(version.substr(0, version.find('.')));
  std::array<wchar_t, LOCALE_NAME_MAX_LENGTH> locale = {};
  if (::LCIDToLocaleName(::GetUserDefaultUILanguage(), locale.data(),
                         LOCALE_NAME_MAX_LENGTH, 0)) {
    setup.windows_locale = locale.data();
  }
  ReadBrowserChoices(setup.choices);

  InstallerDelegate delegate(installer, setup.choices);
  return RunInstallerWindow(::GetModuleHandleW(nullptr), setup, &delegate);
}

}  // namespace elvind::installer_window

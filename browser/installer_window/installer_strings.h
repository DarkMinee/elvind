// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef ELVIND_INSTALLER_WINDOW_INSTALLER_STRINGS_H_
#define ELVIND_INSTALLER_WINDOW_INSTALLER_STRINGS_H_

#include <array>
#include <string_view>

namespace elvind::installer_window {

// The texts of the installer's window. They are here and not in Chromium's
// string files because setup.exe has no resource bundle, and because the
// window changes language while it is open.
struct Strings {
  const wchar_t* locale;  // The value of intl.app_locale.
  const wchar_t* language_name;
  const wchar_t* version;  // Followed by the version number and the suffix.
  const wchar_t* version_suffix;
  const wchar_t* update_subtitle;
  const wchar_t* install;
  const wchar_t* install_for_all;
  const wchar_t* update;
  const wchar_t* options;
  const wchar_t* close_options;
  const wchar_t* just_me;
  const wchar_t* all_users;
  const wchar_t* folder;
  const wchar_t* change_folder;
  const wchar_t* note_just_me;
  const wchar_t* note_all_users;
  const wchar_t* bad_folder;
  const wchar_t* pick_folder;
  const wchar_t* add_to;
  const wchar_t* desktop;
  const wchar_t* start_menu;
  const wchar_t* taskbar_hint;
  const wchar_t* open_when_done;
  const wchar_t* start_with_windows;
  const wchar_t* update_automatically;
  const wchar_t* language;
  const wchar_t* same_as_windows;
  const wchar_t* installing;
  const wchar_t* updating;
  const wchar_t* preparing;
  const wchar_t* copying;
  const wchar_t* finishing;
  const wchar_t* done;
  const wchar_t* opening;
  const wchar_t* ready;
  const wchar_t* ready_subtitle;
  const wchar_t* open_elvind;
  const wchar_t* close;
  const wchar_t* failed;
  const wchar_t* failed_generic;
  const wchar_t* failed_in_use;
  const wchar_t* failed_newer;
  const wchar_t* failed_busy;
  const wchar_t* retry;
};

// English is the first: it is the fallback.
extern const std::array<Strings, 6> kStrings;

// The index in kStrings for a locale such as "it-IT", 0 if there is none.
size_t FindLanguage(std::wstring_view locale);

}  // namespace elvind::installer_window

#endif  // ELVIND_INSTALLER_WINDOW_INSTALLER_STRINGS_H_

// Copyright The Elvind Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Width of the address bar when tabs and toolbar share one row: one width
// at rest and a larger one while it is being used, chosen in Settings >
// Appearance. Header only, so that the Chromium files that use it need no
// new build dependency.

#ifndef ELVIND_TOOLBAR_ADDRESS_BAR_WIDTH_H_
#define ELVIND_TOOLBAR_ADDRESS_BAR_WIDTH_H_

#include <algorithm>

#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_service.h"

namespace elvind::toolbar {

inline constexpr char kAddressBarWidthPref[] = "elvind.toolbar.address_bar_width";
inline constexpr char kAddressBarFocusedWidthPref[] =
    "elvind.toolbar.address_bar_focused_width";

// Widths in DIPs (the "px" of the settings page at 100% zoom).
inline constexpr int kMinWidth = 200;
inline constexpr int kMaxWidth = 1200;
inline constexpr int kDefaultWidth = 420;
inline constexpr int kDefaultFocusedWidth = 680;

struct AddressBarWidth {
  int normal = kDefaultWidth;
  // Never narrower than `normal`.
  int focused = kDefaultFocusedWidth;
};

inline void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterIntegerPref(kAddressBarWidthPref, kDefaultWidth);
  registry->RegisterIntegerPref(kAddressBarFocusedWidthPref,
                                kDefaultFocusedWidth);
}

inline AddressBarWidth GetAddressBarWidth(const PrefService* prefs) {
  AddressBarWidth width;
  if (!prefs || !prefs->FindPreference(kAddressBarWidthPref)) {
    return width;
  }
  width.normal = std::clamp(prefs->GetInteger(kAddressBarWidthPref), kMinWidth,
                            kMaxWidth);
  width.focused =
      std::clamp(prefs->GetInteger(kAddressBarFocusedWidthPref), width.normal,
                 kMaxWidth);
  return width;
}

}  // namespace elvind::toolbar

#endif  // ELVIND_TOOLBAR_ADDRESS_BAR_WIDTH_H_

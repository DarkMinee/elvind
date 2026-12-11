// Copyright The Elvind Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Address bar when tabs and toolbar share one row, chosen in Settings >
// Appearance: one width at rest, a larger one while it is being used, and
// the corner radius. Header only, so that the Chromium files that use it
// need no new build dependency.

#ifndef ELVIND_TOOLBAR_ADDRESS_BAR_WIDTH_H_
#define ELVIND_TOOLBAR_ADDRESS_BAR_WIDTH_H_

#include <algorithm>

#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_service.h"

namespace elvind::toolbar {

inline constexpr char kAddressBarWidthPref[] = "elvind.toolbar.address_bar_width";
inline constexpr char kAddressBarFocusedWidthPref[] =
    "elvind.toolbar.address_bar_focused_width";
inline constexpr char kAddressBarCornerRadiusPref[] =
    "elvind.toolbar.address_bar_corner_radius";
// The side panel button in the toolbar (off by default).
inline constexpr char kSidePanelButtonPref[] =
    "elvind.toolbar.side_panel_button";

// Widths in DIPs (the "px" of the settings page at 100% zoom).
inline constexpr int kMinWidth = 200;
inline constexpr int kMaxWidth = 1200;
inline constexpr int kDefaultWidth = 420;
inline constexpr int kDefaultFocusedWidth = 680;

// Corner radius in DIPs: 14 is a pill (half the bar's height); 6, the
// default, is the same as the tabs.
inline constexpr int kMaxCornerRadius = 14;
inline constexpr int kDefaultCornerRadius = 6;

struct AddressBarWidth {
  int normal = kDefaultWidth;
  // Never narrower than `normal`.
  int focused = kDefaultFocusedWidth;
};

inline void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterIntegerPref(kAddressBarWidthPref, kDefaultWidth);
  registry->RegisterIntegerPref(kAddressBarFocusedWidthPref,
                                kDefaultFocusedWidth);
  registry->RegisterIntegerPref(kAddressBarCornerRadiusPref,
                                kDefaultCornerRadius);
  registry->RegisterBooleanPref(kSidePanelButtonPref, false);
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

inline int GetAddressBarCornerRadius(const PrefService* prefs) {
  if (!prefs || !prefs->FindPreference(kAddressBarCornerRadiusPref)) {
    return kDefaultCornerRadius;
  }
  return std::clamp(prefs->GetInteger(kAddressBarCornerRadiusPref), 0,
                    kMaxCornerRadius);
}

}  // namespace elvind::toolbar

#endif  // ELVIND_TOOLBAR_ADDRESS_BAR_WIDTH_H_

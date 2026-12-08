// Copyright The Elvind Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// How tabs look in the horizontal tab strip: width, close button, icon and
// title. Chosen in Settings > Appearance and kept in the profile prefs.
// Header only, so that the Chromium files that use it need no new build
// dependency.

#ifndef ELVIND_TABS_TAB_APPEARANCE_H_
#define ELVIND_TABS_TAB_APPEARANCE_H_

#include <algorithm>

#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_service.h"

namespace elvind::tabs {

// Prefs. The values of the int prefs are the enums below.
inline constexpr char kWidthModePref[] = "elvind.tabs.width_mode";
inline constexpr char kCustomWidthPref[] = "elvind.tabs.custom_width";
inline constexpr char kCloseButtonPref[] = "elvind.tabs.close_button";
inline constexpr char kShowIconPref[] = "elvind.tabs.show_icon";
inline constexpr char kShowTitlePref[] = "elvind.tabs.show_title";
inline constexpr char kCornerRadiusPref[] = "elvind.tabs.corner_radius";

enum class WidthMode {
  // The usual Chromium width.
  kDefault = 0,
  // As wide as icon, title and close button need, up to kAdaptiveMaxWidth.
  kAdaptive = 1,
  // Only the icon, as narrow as a pinned tab.
  kIconsOnly = 2,
  // The width in kCustomWidthPref.
  kCustom = 3,
};

enum class CloseButton {
  kAlways = 0,
  kOnHover = 1,
};

// Widths in DIPs (the "px" of the settings page at 100% zoom).
inline constexpr int kAdaptiveMaxWidth = 240;
inline constexpr int kCustomMinWidth = 60;
inline constexpr int kCustomMaxWidth = 400;
inline constexpr int kCustomDefaultWidth = 160;
// Corner radius of the tab shape: 0 square, up to kMaxCornerRadius.
inline constexpr int kMaxCornerRadius = 12;
inline constexpr int kDefaultCornerRadius = 6;

struct Appearance {
  WidthMode width_mode = WidthMode::kDefault;
  int custom_width = kCustomDefaultWidth;
  CloseButton close_button = CloseButton::kOnHover;
  bool show_icon = true;
  bool show_title = true;
  int corner_radius = kDefaultCornerRadius;

  // The close button shows only under the mouse; always so with icons only,
  // where it takes the place of the icon.
  bool close_on_hover() const {
    return close_button == CloseButton::kOnHover ||
           width_mode == WidthMode::kIconsOnly;
  }
  // Icons only always shows the icon and never the title.
  bool icon_visible() const {
    return show_icon || width_mode == WidthMode::kIconsOnly;
  }
  bool title_visible() const {
    return show_title && width_mode != WidthMode::kIconsOnly;
  }
};

inline void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterIntegerPref(kWidthModePref,
                                static_cast<int>(WidthMode::kDefault));
  registry->RegisterIntegerPref(kCustomWidthPref, kCustomDefaultWidth);
  registry->RegisterIntegerPref(kCloseButtonPref,
                                static_cast<int>(CloseButton::kOnHover));
  registry->RegisterBooleanPref(kShowIconPref, true);
  registry->RegisterBooleanPref(kShowTitlePref, true);
  registry->RegisterIntegerPref(kCornerRadiusPref, kDefaultCornerRadius);
}

// Reads the prefs, correcting values out of range. With no prefs (tests),
// the defaults.
inline Appearance GetAppearance(const PrefService* prefs) {
  Appearance appearance;
  if (!prefs || !prefs->FindPreference(kWidthModePref)) {
    return appearance;
  }
  const int width_mode = prefs->GetInteger(kWidthModePref);
  if (width_mode >= static_cast<int>(WidthMode::kDefault) &&
      width_mode <= static_cast<int>(WidthMode::kCustom)) {
    appearance.width_mode = static_cast<WidthMode>(width_mode);
  }
  appearance.custom_width = std::clamp(prefs->GetInteger(kCustomWidthPref),
                                       kCustomMinWidth, kCustomMaxWidth);
  if (prefs->GetInteger(kCloseButtonPref) ==
      static_cast<int>(CloseButton::kAlways)) {
    appearance.close_button = CloseButton::kAlways;
  }
  appearance.corner_radius =
      std::clamp(prefs->GetInteger(kCornerRadiusPref), 0, kMaxCornerRadius);
  appearance.show_icon = prefs->GetBoolean(kShowIconPref);
  appearance.show_title = prefs->GetBoolean(kShowTitlePref);
  // One of the two must stay: without both, the icon.
  if (!appearance.show_icon && !appearance.show_title) {
    appearance.show_icon = true;
  }
  return appearance;
}

}  // namespace elvind::tabs

#endif  // ELVIND_TABS_TAB_APPEARANCE_H_

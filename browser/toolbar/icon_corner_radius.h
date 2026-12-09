// Copyright The Elvind Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Corner radius of the icon buttons (back, reload, menu, the buttons of the
// tab row, the icons in the address bar, the close button of tabs), chosen
// in Settings > Appearance. Header only, so that the Chromium files that use
// it need no new build dependency.

#ifndef ELVIND_TOOLBAR_ICON_CORNER_RADIUS_H_
#define ELVIND_TOOLBAR_ICON_CORNER_RADIUS_H_

#include <algorithm>

#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_service.h"

namespace elvind::toolbar {

inline constexpr char kIconCornerRadiusPref[] =
    "elvind.toolbar.icon_corner_radius";

// In DIPs. A button is never rounder than a circle, whatever the setting.
// 6, the default, is the same as the tabs and the address bar.
inline constexpr int kMaxIconCornerRadius = 14;
inline constexpr int kDefaultIconCornerRadius = 6;

inline void RegisterIconPrefs(user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterIntegerPref(kIconCornerRadiusPref,
                                kDefaultIconCornerRadius);
}

inline int GetIconCornerRadius(const PrefService* prefs) {
  if (!prefs || !prefs->FindPreference(kIconCornerRadiusPref)) {
    return kDefaultIconCornerRadius;
  }
  return std::clamp(prefs->GetInteger(kIconCornerRadiusPref), 0,
                    kMaxIconCornerRadius);
}

}  // namespace elvind::toolbar

#endif  // ELVIND_TOOLBAR_ICON_CORNER_RADIUS_H_

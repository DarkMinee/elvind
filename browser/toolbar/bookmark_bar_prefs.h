// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// How rounded the highlight of the bookmarks is (Settings > Appearance).

#ifndef ELVIND_TOOLBAR_BOOKMARK_BAR_PREFS_H_
#define ELVIND_TOOLBAR_BOOKMARK_BAR_PREFS_H_

#include <algorithm>

#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_service.h"

namespace elvind::toolbar {

inline constexpr char kBookmarkCornerRadiusPref[] =
    "elvind.bookmarks.corner_radius";

// In DIPs: 12 is a pill. 6, the default, as tabs and icons.
inline constexpr int kMaxBookmarkCornerRadius = 12;
inline constexpr int kDefaultBookmarkCornerRadius = 6;

inline void RegisterBookmarkPrefs(user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterIntegerPref(kBookmarkCornerRadiusPref,
                                kDefaultBookmarkCornerRadius);
}

inline int GetBookmarkCornerRadius(const PrefService* prefs) {
  if (!prefs || !prefs->FindPreference(kBookmarkCornerRadiusPref)) {
    return kDefaultBookmarkCornerRadius;
  }
  return std::clamp(prefs->GetInteger(kBookmarkCornerRadiusPref), 0,
                    kMaxBookmarkCornerRadius);
}

}  // namespace elvind::toolbar

#endif  // ELVIND_TOOLBAR_BOOKMARK_BAR_PREFS_H_

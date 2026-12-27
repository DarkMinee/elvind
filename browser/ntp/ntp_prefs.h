// Copyright The Elvind Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// The new tab page of Elvind (ADR 14): its background, night or day, and the
// shortcuts. Chosen in Settings > Appearance and at the first run, kept in the
// profile prefs. Header only, so that the Chromium files that use it need no
// new build dependency.

#ifndef ELVIND_NTP_NTP_PREFS_H_
#define ELVIND_NTP_NTP_PREFS_H_

#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_service.h"

namespace elvind::ntp {

// A Background.
inline constexpr char kBackgroundPref[] = "elvind.ntp.background";
// A Variant.
inline constexpr char kVariantPref[] = "elvind.ntp.variant";
// Whether the most visited sites show under the search box.
inline constexpr char kShowShortcutsPref[] = "elvind.ntp.show_shortcuts";
// Whether the first run is over (finished or skipped). Until then the new tab
// page shows its steps (elvind/welcome). "Rifai la configurazione iniziale" in
// Settings > Appearance turns it off again.
inline constexpr char kWelcomeDonePref[] = "elvind.welcome.done";

enum class Background {
  // Curtains of light that sway (default).
  kAurora = 0,
  // Ribbons of hundreds of threads that float and follow the mouse.
  kSeta = 1,
};

enum class Variant {
  // Night with the dark theme, day with the light one (default).
  kFollowTheme = 0,
  kNight = 1,
  kDay = 2,
};

inline void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterIntegerPref(kBackgroundPref,
                                static_cast<int>(Background::kAurora));
  registry->RegisterIntegerPref(kVariantPref,
                                static_cast<int>(Variant::kFollowTheme));
  registry->RegisterBooleanPref(kShowShortcutsPref, true);
  registry->RegisterBooleanPref(kWelcomeDonePref, false);
}

inline Background GetBackground(const PrefService* prefs) {
  return prefs && prefs->FindPreference(kBackgroundPref) &&
                 prefs->GetInteger(kBackgroundPref) == 1
             ? Background::kSeta
             : Background::kAurora;
}

inline Variant GetVariant(const PrefService* prefs) {
  const int v = prefs && prefs->FindPreference(kVariantPref)
                    ? prefs->GetInteger(kVariantPref)
                    : 0;
  return v == 1 ? Variant::kNight : v == 2 ? Variant::kDay
                                           : Variant::kFollowTheme;
}

// Whether the page shows its night version. `theme_is_dark` is the color
// scheme the browser shows the page with.
inline bool IsNight(const PrefService* prefs, bool theme_is_dark) {
  switch (GetVariant(prefs)) {
    case Variant::kNight:
      return true;
    case Variant::kDay:
      return false;
    case Variant::kFollowTheme:
      return theme_is_dark;
  }
  return theme_is_dark;
}

inline bool ShowShortcuts(const PrefService* prefs) {
  return !prefs || !prefs->FindPreference(kShowShortcutsPref) ||
         prefs->GetBoolean(kShowShortcutsPref);
}

}  // namespace elvind::ntp

#endif  // ELVIND_NTP_NTP_PREFS_H_

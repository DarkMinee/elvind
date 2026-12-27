// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// How the top bar is arranged (Settings > Appearance): the address bar and
// the tabs on one row, or the tabs on a row of their own under it.

#ifndef ELVIND_TOOLBAR_TOP_BAR_LAYOUT_H_
#define ELVIND_TOOLBAR_TOP_BAR_LAYOUT_H_

#include <algorithm>

#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_service.h"

namespace elvind::toolbar {

enum class TopBarLayout {
  kSingleRow = 0,
  kTabsBelow = 1,
};

// Where the address bar is on its row, when the tabs are below or in a column.
enum class AddressBarAlignment {
  kLeft = 0,
  kCenter = 1,
  kRight = 2,
};

inline constexpr char kTopBarLayoutPref[] = "elvind.toolbar.layout";
inline constexpr char kAddressBarAlignmentPref[] =
    "elvind.toolbar.address_bar_alignment";

inline void RegisterTopBarPrefs(user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterIntegerPref(kTopBarLayoutPref,
                                static_cast<int>(TopBarLayout::kSingleRow));
  registry->RegisterIntegerPref(
      kAddressBarAlignmentPref,
      static_cast<int>(AddressBarAlignment::kLeft));
}

inline bool AreTabsBelow(const PrefService* prefs) {
  return prefs && prefs->FindPreference(kTopBarLayoutPref) &&
         prefs->GetInteger(kTopBarLayoutPref) ==
             static_cast<int>(TopBarLayout::kTabsBelow);
}

inline AddressBarAlignment GetAddressBarAlignment(const PrefService* prefs) {
  if (!prefs || !prefs->FindPreference(kAddressBarAlignmentPref)) {
    return AddressBarAlignment::kLeft;
  }
  return static_cast<AddressBarAlignment>(
      std::clamp(prefs->GetInteger(kAddressBarAlignmentPref), 0, 2));
}

}  // namespace elvind::toolbar

#endif  // ELVIND_TOOLBAR_TOP_BAR_LAYOUT_H_

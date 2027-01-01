// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Settings of the ad blocker (ADR 9), shown in Settings > Privacy
// and security > Ad and tracker blocking.

#ifndef ELVIND_ADBLOCK_ADBLOCK_PREFS_H_
#define ELVIND_ADBLOCK_ADBLOCK_PREFS_H_

class GURL;
class PrefRegistrySimple;
class PrefService;

namespace user_prefs {
class PrefRegistrySyncable;
}

namespace elvind::adblock {

// Block ads and trackers. On by default.
inline constexpr char kEnabledPref[] = "elvind.adblock.enabled";
// Show the shield in the toolbar. On by default; blocking does not depend
// on it.
inline constexpr char kShowShieldPref[] = "elvind.adblock.show_shield";
// Show the number of blocked items on the shield. Off by default.
inline constexpr char kShowCountPref[] = "elvind.adblock.show_count";
// Hosts where blocking is turned off, as a list of strings.
inline constexpr char kAllowedSitesPref[] = "elvind.adblock.allowed_sites";

// Local State settings, shared by all profiles like the engine:
// Addresses of the user's own filter lists, one per line.
inline constexpr char kCustomListsPref[] = "elvind.adblock.custom_lists";
// The user's own rules, in Adblock Plus syntax.
inline constexpr char kCustomRulesPref[] = "elvind.adblock.custom_rules";
// "Aggressive" blocking level: adds the lists against cookie notices and
// other annoyances. Off ("Standard") by default.
inline constexpr char kAggressivePref[] = "elvind.adblock.aggressive";
// Hide cookie notices also at the Standard level, never answering them. Off
// by default.
inline constexpr char kHideCookieNoticesPref[] =
    "elvind.adblock.hide_cookie_notices";

void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry);
void RegisterLocalStatePrefs(PrefRegistrySimple* registry);

// Whether blocking applies to the page at `page_url`.
bool IsBlockingEnabledFor(const PrefService* prefs, const GURL& page_url);

// Turns blocking on or off for the host of `page_url`.
void SetBlockingEnabledForSite(PrefService* prefs,
                               const GURL& page_url,
                               bool enabled);

}  // namespace elvind::adblock

#endif  // ELVIND_ADBLOCK_ADBLOCK_PREFS_H_

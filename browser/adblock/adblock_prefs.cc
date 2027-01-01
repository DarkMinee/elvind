// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/adblock/adblock_prefs.h"

#include <string>

#include "base/values.h"
#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "url/gurl.h"

namespace elvind::adblock {

void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterBooleanPref(kEnabledPref, true);
  registry->RegisterBooleanPref(kShowShieldPref, true);
  registry->RegisterBooleanPref(kShowCountPref, false);
  registry->RegisterListPref(kAllowedSitesPref);
}

void RegisterLocalStatePrefs(PrefRegistrySimple* registry) {
  registry->RegisterStringPref(kCustomListsPref, std::string());
  registry->RegisterStringPref(kCustomRulesPref, std::string());
  registry->RegisterBooleanPref(kAggressivePref, false);
  registry->RegisterBooleanPref(kHideCookieNoticesPref, false);
}

bool IsBlockingEnabledFor(const PrefService* prefs, const GURL& page_url) {
  if (!prefs || !prefs->GetBoolean(kEnabledPref)) {
    return false;
  }
  const std::string host(page_url.host());
  for (const base::Value& site : prefs->GetList(kAllowedSitesPref)) {
    if (site.is_string() && site.GetString() == host) {
      return false;
    }
  }
  return true;
}

void SetBlockingEnabledForSite(PrefService* prefs,
                               const GURL& page_url,
                               bool enabled) {
  const std::string host(page_url.host());
  if (host.empty()) {
    return;
  }
  ScopedListPrefUpdate update(*prefs, kAllowedSitesPref);
  base::ListValue& list = update.Get();
  list.EraseValue(base::Value(host));
  if (!enabled) {
    list.Append(host);
  }
}

}  // namespace elvind::adblock

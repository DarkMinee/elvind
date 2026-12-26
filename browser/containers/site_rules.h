// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The sites that always open in a container (ADR 16), as they are kept in the
// profile preferences. No browser code, so that it can be tested alone.

#ifndef ELVIND_CONTAINERS_SITE_RULES_H_
#define ELVIND_CONTAINERS_SITE_RULES_H_

#include <functional>
#include <map>
#include <string>

#include "base/values.h"

class GURL;

namespace elvind::containers {

// The id of a container by site.
using SiteRules = std::map<std::string, std::string, std::less<>>;

// What a rule for `url` covers: the domain with all its subdomains
// ("example.co.uk"), or the host alone where there is no such domain (an
// address, "localhost"). Empty if `url` is not a web page.
std::string GetSite(const GURL& url);

// Leaves out what cannot be a rule.
SiteRules ParseSiteRules(const base::DictValue& dict);
base::DictValue SiteRulesToValue(const SiteRules& rules);

}  // namespace elvind::containers

#endif  // ELVIND_CONTAINERS_SITE_RULES_H_

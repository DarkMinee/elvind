// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/containers/site_rules.h"

#include "base/strings/strcat.h"
#include "elvind/containers/container_list.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "url/gurl.h"

namespace elvind::containers {

std::string GetSite(const GURL& url) {
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
    return std::string();
  }
  // With the private registries: the sites of two users of the same host
  // ("a.github.io" and "b.github.io") are two.
  std::string domain = net::registry_controlled_domains::GetDomainAndRegistry(
      url, net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
  return domain.empty() ? std::string(url.host()) : domain;
}

SiteRules ParseSiteRules(const base::DictValue& dict) {
  SiteRules rules;
  for (const auto [site, id] : dict) {
    if (id.is_string() && IsValidId(id.GetString()) &&
        !IsTemporaryId(id.GetString()) &&
        GetSite(GURL(base::StrCat({"https://", site}))) == site) {
      rules.emplace(site, id.GetString());
    }
  }
  return rules;
}

base::DictValue SiteRulesToValue(const SiteRules& rules) {
  base::DictValue dict;
  for (const auto& [site, id] : rules) {
    dict.Set(site, id);
  }
  return dict;
}

}  // namespace elvind::containers

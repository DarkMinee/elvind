// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/adblock/domain_resolver.h"

#include <string>
#include <string_view>

#include "net/base/registry_controlled_domains/registry_controlled_domain.h"

namespace elvind::adblock::ffi {

rust::String GetRegistrableDomain(rust::Str host) {
  std::string domain =
      net::registry_controlled_domains::GetDomainAndRegistry(
          std::string_view(host.data(), host.size()),
          net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
  return rust::String(domain);
}

}  // namespace elvind::adblock::ffi

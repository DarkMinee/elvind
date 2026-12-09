// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Lets the adblock-rust engine use Chromium's public suffix list to find
// the registrable domain of a host ("news.example.co.uk" → "example.co.uk").

#ifndef ELVIND_ADBLOCK_DOMAIN_RESOLVER_H_
#define ELVIND_ADBLOCK_DOMAIN_RESOLVER_H_

#include "third_party/rust/cxx/v1/cxx.h"

namespace elvind::adblock::ffi {

rust::String GetRegistrableDomain(rust::Str host);

}  // namespace elvind::adblock::ffi

#endif  // ELVIND_ADBLOCK_DOMAIN_RESOLVER_H_

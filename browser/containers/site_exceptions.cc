// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/containers/site_exceptions.h"

#include <utility>

#include "elvind/containers/site_rules.h"
#include "url/gurl.h"

namespace elvind::containers {

SiteExceptions::SiteExceptions(content::WebContents* contents)
    : content::WebContentsUserData<SiteExceptions>(*contents) {}

SiteExceptions::~SiteExceptions() = default;

// static
void SiteExceptions::Add(content::WebContents* contents, const GURL& url) {
  std::string site = GetSite(url);
  if (!site.empty()) {
    CreateForWebContents(contents);
    FromWebContents(contents)->sites_.insert(std::move(site));
  }
}

// static
bool SiteExceptions::Has(content::WebContents* contents, const GURL& url) {
  const SiteExceptions* const exceptions = FromWebContents(contents);
  return exceptions && exceptions->sites_.contains(GetSite(url));
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(SiteExceptions);

}  // namespace elvind::containers

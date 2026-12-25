// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The sites the user opened by hand in the container of a tab (ADR 16): in that
// tab their rule does not count, "just this once".

#ifndef ELVIND_CONTAINERS_SITE_EXCEPTIONS_H_
#define ELVIND_CONTAINERS_SITE_EXCEPTIONS_H_

#include <set>
#include <string>

#include "content/public/browser/web_contents_user_data.h"

class GURL;

namespace elvind::containers {

class SiteExceptions : public content::WebContentsUserData<SiteExceptions> {
 public:
  ~SiteExceptions() override;

  // Until `contents` closes, the site of `url` stays in its container.
  static void Add(content::WebContents* contents, const GURL& url);
  static bool Has(content::WebContents* contents, const GURL& url);

 private:
  explicit SiteExceptions(content::WebContents* contents);

  friend WebContentsUserData;
  WEB_CONTENTS_USER_DATA_KEY_DECL();

  std::set<std::string> sites_;
};

}  // namespace elvind::containers

#endif  // ELVIND_CONTAINERS_SITE_EXCEPTIONS_H_

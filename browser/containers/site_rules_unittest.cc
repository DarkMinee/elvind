// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/containers/site_rules.h"

#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace elvind::containers {
namespace {

TEST(ElvindSiteRulesTest, SiteIsTheDomainWithItsSubdomains) {
  EXPECT_EQ(GetSite(GURL("https://example.com/a?b#c")), "example.com");
  EXPECT_EQ(GetSite(GURL("http://mail.example.com:8080/")), "example.com");
  EXPECT_EQ(GetSite(GURL("https://www.example.co.uk/")), "example.co.uk");
}

TEST(ElvindSiteRulesTest, UsersOfOneHostAreSeparateSites) {
  EXPECT_EQ(GetSite(GURL("https://a.github.io/")), "a.github.io");
  EXPECT_EQ(GetSite(GURL("https://b.github.io/")), "b.github.io");
}

TEST(ElvindSiteRulesTest, HostWithoutADomain) {
  EXPECT_EQ(GetSite(GURL("http://localhost:8016/")), "localhost");
  EXPECT_EQ(GetSite(GURL("http://127.0.0.1:8016/")), "127.0.0.1");
  EXPECT_EQ(GetSite(GURL("http://[::1]/")), "[::1]");
}

TEST(ElvindSiteRulesTest, OnlyWebPages) {
  for (const char* url :
       {"", "about:blank", "chrome://settings/", "file:///C:/a.html",
        "data:text/html,example.com", "chrome-extension://abcdef/a.html"}) {
    EXPECT_EQ(GetSite(GURL(url)), "") << url;
  }
}

TEST(ElvindSiteRulesTest, LeavesOutWhatCannotBeARule) {
  base::DictValue dict;
  dict.Set("example.com", "work");
  dict.Set("127.0.0.1", "banking");
  // Never asked for: a subdomain, a path, a container that cannot be.
  dict.Set("mail.example.com", "work");
  dict.Set("example.org/a", "work");
  dict.Set("example.net", "../work");
  dict.Set("example.edu", "t-0123");
  dict.Set("example.info", 1);
  EXPECT_EQ(ParseSiteRules(dict),
            (SiteRules{{"example.com", "work"}, {"127.0.0.1", "banking"}}));
}

}  // namespace
}  // namespace elvind::containers

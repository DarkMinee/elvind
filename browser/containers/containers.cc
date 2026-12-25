// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/containers/containers.h"

#include <algorithm>

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/security_principal.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/web_contents.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace elvind::containers {

BASE_FEATURE(kElvindContainers, base::FEATURE_DISABLED_BY_DEFAULT);

namespace {

constexpr char kDomainPrefix[] = "elvind-container-";

// A SiteInstance made for about:blank has no site, and without a site Chromium
// forgets the partition. A tab that starts on such a page gets this site until
// its first real page.
constexpr char kPlaceholderUrl[] = "https://container.invalid/";

constexpr Container kContainers[] = {
    {"personal", u"Personale"},
    {"work", u"Lavoro"},
    {"banking", u"Banca"},
    {"shopping", u"Acquisti"},
};

std::string GetDomain(std::string_view id) {
  return base::StrCat({kDomainPrefix, id});
}

}  // namespace

base::span<const Container> GetContainers() {
  return kContainers;
}

std::string GetContainerId(content::WebContents* contents) {
  const std::string& domain = contents->GetPrimaryMainFrame()
                                  ->GetSiteInstance()
                                  ->GetSecurityPrincipal()
                                  .GetStoragePartitionConfig()
                                  .partition_domain();
  std::optional<std::string_view> id =
      base::RemovePrefix(domain, kDomainPrefix);
  return id ? std::string(*id) : std::string();
}

scoped_refptr<content::SiteInstance> CreateSiteInstance(
    content::BrowserContext* browser_context,
    std::string_view id,
    const GURL& url) {
  if (!base::FeatureList::IsEnabled(kElvindContainers) ||
      !std::ranges::contains(kContainers, id, &Container::id)) {
    return nullptr;
  }
  const GURL site_url = content::SiteInstance::ShouldAssignSiteForURL(url)
                            ? url
                            : GURL(kPlaceholderUrl);
  // An off-the-record profile gets a partition in memory in any case.
  return content::SiteInstance::CreateForFixedStoragePartition(
      browser_context, site_url,
      content::StoragePartitionConfig::Create(browser_context, GetDomain(id),
                                              /*partition_name=*/"",
                                              /*in_memory=*/false));
}

scoped_refptr<content::SiteInstance> CreateSiteInstanceLike(
    content::WebContents* source,
    content::BrowserContext* browser_context,
    const GURL& url) {
  if (!source || source->GetBrowserContext() != browser_context ||
      !(url.SchemeIsHTTPOrHTTPS() || url.SchemeIsBlob() || url.IsAboutBlank() ||
        url.SchemeIs(url::kDataScheme))) {
    return nullptr;
  }
  return CreateSiteInstance(browser_context, GetContainerId(source), url);
}

scoped_refptr<content::SiteInstance> CreateSiteInstanceForRestore(
    content::BrowserContext* browser_context,
    const std::map<std::string, std::string>& extra_data,
    const GURL& url) {
  auto it = extra_data.find(kTabExtraDataKey);
  return it == extra_data.end()
             ? nullptr
             : CreateSiteInstance(browser_context, it->second, url);
}

std::unordered_set<base::FilePath> GetStoragePaths(
    const base::FilePath& profile_path) {
  // As in content/browser/storage_partition_impl_map.cc.
  const base::FilePath root =
      profile_path.AppendASCII("Storage").AppendASCII("ext");
  std::unordered_set<base::FilePath> paths;
  for (const Container& container : kContainers) {
    paths.insert(root.AppendASCII(GetDomain(container.id)).AppendASCII("def"));
  }
  return paths;
}

}  // namespace elvind::containers

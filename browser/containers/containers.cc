// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/containers/containers.h"

#include <optional>

#include "base/check.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "chrome/common/webui_url_constants.h"
#include "components/user_prefs/user_prefs.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/security_principal.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/url_constants.h"
#include "elvind/containers/container_list.h"
#include "elvind/containers/container_store.h"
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

}  // namespace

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

const Container* GetContainer(content::WebContents* contents) {
  const ContainerStore* const store =
      contents ? ContainerStore::From(contents->GetBrowserContext()) : nullptr;
  if (!store) {
    return nullptr;
  }
  const std::string id = GetContainerId(contents);
  return id.empty() ? nullptr : store->Find(id);
}

scoped_refptr<content::SiteInstance> CreateSiteInstance(
    content::BrowserContext* browser_context,
    std::string_view id,
    const GURL& url) {
  const ContainerStore* const store =
      id.empty() ? nullptr : ContainerStore::From(browser_context);
  if (!store || !store->IsUsable(id)) {
    return nullptr;
  }
  const GURL site_url = content::SiteInstance::ShouldAssignSiteForURL(url)
                            ? url
                            : GURL(kPlaceholderUrl);
  return content::SiteInstance::CreateForFixedStoragePartition(
      browser_context, site_url, GetPartitionConfig(browser_context, id));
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

bool CanRestore(content::BrowserContext* browser_context,
                const std::map<std::string, std::string>& extra_data) {
  auto it = extra_data.find(kTabExtraDataKey);
  if (it == extra_data.end()) {
    return true;
  }
  const ContainerStore* const store = ContainerStore::From(browser_context);
  return store && store->IsUsable(it->second);
}

bool IsContainerUrl(const GURL& url) {
  return url.is_empty() || url.SchemeIsHTTPOrHTTPS() ||
         (url.SchemeIs(content::kChromeUIScheme) &&
          (url.host() == chrome::kChromeUINewTabHost ||
           url.host() == chrome::kChromeUINewTabPageHost));
}

std::string GetPartitionDomain(std::string_view id) {
  CHECK(IsValidId(id));
  return base::StrCat({kDomainPrefix, id});
}

content::StoragePartitionConfig GetPartitionConfig(
    content::BrowserContext* browser_context,
    std::string_view id) {
  return content::StoragePartitionConfig::Create(
      browser_context, GetPartitionDomain(id), /*partition_name=*/"",
      /*in_memory=*/IsTemporaryId(id));
}

base::FilePath GetStoragePath(const base::FilePath& profile_path,
                              std::string_view id) {
  return profile_path.AppendASCII("Storage")
      .AppendASCII("ext")
      .AppendASCII(GetPartitionDomain(id))
      .AppendASCII("def");
}

std::unordered_set<base::FilePath> GetStoragePaths(
    content::BrowserContext* browser_context) {
  std::unordered_set<base::FilePath> paths;
  for (const Container& container :
       ReadContainers(user_prefs::UserPrefs::Get(browser_context))) {
    paths.insert(GetStoragePath(browser_context->GetPath(), container.id));
  }
  return paths;
}

}  // namespace elvind::containers

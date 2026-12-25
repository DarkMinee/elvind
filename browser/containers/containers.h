// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Containers: tabs that keep their own cookies and site data, so that two
// accounts of the same site can be open side by side (ADR 16).
//
// Each container is a StoragePartition domain of its own. A tab is in a
// container because its SiteInstance has that partition, fixed: there is no
// other record, so the tab and its data cannot disagree.
//
// This is the technical proof (phase 0): the feature is off by default and the
// containers are the four built-in ones.

#ifndef ELVIND_CONTAINERS_CONTAINERS_H_
#define ELVIND_CONTAINERS_CONTAINERS_H_

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>

#include "base/containers/span.h"
#include "base/feature_list.h"
#include "base/files/file_path.h"
#include "base/memory/scoped_refptr.h"

class GURL;

namespace content {
class BrowserContext;
class SiteInstance;
class WebContents;
}  // namespace content

namespace elvind::containers {

BASE_DECLARE_FEATURE(kElvindContainers);

struct Container {
  // Part of the folder name on disk and of the saved session: never change one.
  std::string_view id;
  std::u16string_view name;
};

base::span<const Container> GetContainers();

// The key of the container's id in the extra data of a saved tab.
inline constexpr char kTabExtraDataKey[] = "elvind_container";

// The id of the container `contents` is in, empty if in none.
std::string GetContainerId(content::WebContents* contents);

// A SiteInstance that puts a new tab for `url` in the container `id`. Null, for
// no container, if the feature is off or there is no such container.
scoped_refptr<content::SiteInstance> CreateSiteInstance(
    content::BrowserContext* browser_context,
    std::string_view id,
    const GURL& url);

// The same, for the container `source` is in. Null if `source` is null, in no
// container or in another profile, or if `url` is a page of the browser or of
// an extension.
scoped_refptr<content::SiteInstance> CreateSiteInstanceLike(
    content::WebContents* source,
    content::BrowserContext* browser_context,
    const GURL& url);

// The same, for a tab saved with `extra_data`.
scoped_refptr<content::SiteInstance> CreateSiteInstanceForRestore(
    content::BrowserContext* browser_context,
    const std::map<std::string, std::string>& extra_data,
    const GURL& url);

// The folders of the containers in the profile at `profile_path`: Chromium's
// cleanup of unused partitions must leave them alone, also with the feature
// off.
std::unordered_set<base::FilePath> GetStoragePaths(
    const base::FilePath& profile_path);

}  // namespace elvind::containers

#endif  // ELVIND_CONTAINERS_CONTAINERS_H_

// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/importer/chromium_profiles_win.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/base_paths_win.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/json/json_reader.h"
#include "base/path_service.h"
#include "base/strings/utf_string_conversions.h"
#include "base/threading/scoped_blocking_call.h"
#include "base/values.h"
#include "components/user_data_importer/common/importer_data_types.h"
#include "components/user_data_importer/common/importer_type.h"

namespace elvind {

namespace {

struct KnownBrowser {
  const char16_t* name;
  int base_dir;  // base::DIR_LOCAL_APP_DATA or base::DIR_ROAMING_APP_DATA.
  const wchar_t* user_data_dir;
};

// Brand names are not translated.
constexpr KnownBrowser kKnownBrowsers[] = {
    {u"Google Chrome", base::DIR_LOCAL_APP_DATA, L"Google\\Chrome\\User Data"},
    {u"Microsoft Edge", base::DIR_LOCAL_APP_DATA,
     L"Microsoft\\Edge\\User Data"},
    {u"Brave", base::DIR_LOCAL_APP_DATA,
     L"BraveSoftware\\Brave-Browser\\User Data"},
    {u"Vivaldi", base::DIR_LOCAL_APP_DATA, L"Vivaldi\\User Data"},
    {u"Opera", base::DIR_ROAMING_APP_DATA, L"Opera Software\\Opera Stable"},
    {u"Opera GX", base::DIR_ROAMING_APP_DATA,
     L"Opera Software\\Opera GX Stable"},
    {u"Chromium", base::DIR_LOCAL_APP_DATA, L"Chromium\\User Data"},
};

bool HasData(const base::FilePath& profile_dir) {
  return base::PathExists(profile_dir.Append(L"Bookmarks")) ||
         base::PathExists(profile_dir.Append(L"History"));
}

// Profile folders and their display names, from the browser's "Local State".
std::vector<std::pair<base::FilePath, std::u16string>> FindProfiles(
    const base::FilePath& user_data_dir) {
  std::vector<std::pair<base::FilePath, std::u16string>> result;

  std::string json;
  if (base::ReadFileToString(user_data_dir.Append(L"Local State"), &json)) {
    std::optional<base::DictValue> state =
        base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
    const base::DictValue* cache =
        state ? state->FindDictByDottedPath("profile.info_cache") : nullptr;
    if (cache) {
      for (const auto [dir_name, info] : *cache) {
        base::FilePath dir =
            user_data_dir.Append(base::FilePath::FromUTF8Unsafe(dir_name));
        if (!HasData(dir)) {
          continue;
        }
        const base::DictValue* info_dict = info.GetIfDict();
        const std::string* name =
            info_dict ? info_dict->FindString("name") : nullptr;
        result.emplace_back(dir, base::UTF8ToUTF16(name ? *name : dir_name));
      }
    }
  }

  // Browsers that keep a single profile, such as Opera, may have no list:
  // the profile is "Default" or the folder itself.
  if (result.empty()) {
    for (const base::FilePath& dir :
         {user_data_dir.Append(L"Default"), user_data_dir}) {
      if (HasData(dir)) {
        result.emplace_back(dir, std::u16string());
        break;
      }
    }
  }
  return result;
}

}  // namespace

void DetectChromiumProfiles(
    std::vector<user_data_importer::SourceProfile>* profiles) {
  base::ScopedBlockingCall scoped_blocking_call(FROM_HERE,
                                                base::BlockingType::MAY_BLOCK);
  for (const KnownBrowser& browser : kKnownBrowsers) {
    base::FilePath base_dir;
    if (!base::PathService::Get(browser.base_dir, &base_dir)) {
      continue;
    }
    std::vector<std::pair<base::FilePath, std::u16string>> found =
        FindProfiles(base_dir.Append(browser.user_data_dir));
    for (const auto& [dir, profile_name] : found) {
      user_data_importer::SourceProfile profile;
      profile.importer_name = browser.name;
      // Name the profile only when there is more than one to choose from.
      if (found.size() > 1 && !profile_name.empty()) {
        profile.importer_name += u" - " + profile_name;
      }
      profile.profile = profile_name;
      profile.importer_type = user_data_importer::TYPE_CHROMIUM;
      profile.source_path = dir;
      profile.services_supported =
          user_data_importer::HISTORY | user_data_importer::FAVORITES |
          user_data_importer::PASSWORDS | user_data_importer::SEARCH_ENGINES;
      profiles->push_back(profile);
    }
  }
}

}  // namespace elvind

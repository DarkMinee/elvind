// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#ifdef UNSAFE_BUFFERS_BUILD
// DPAPI hands back a raw pointer and a length.
#pragma allow_unsafe_buffers
#endif

#include "elvind/importer/chromium_importer_win.h"

#include <windows.h>

#include <wincrypt.h>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/base64.h"
#include "base/containers/span.h"
#include "base/files/file_util.h"
#include "base/json/json_reader.h"
#include "base/logging.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "base/values.h"
#include "chrome/common/importer/importer_bridge.h"
#include "chrome/grit/generated_resources.h"
#include "components/user_data_importer/common/imported_bookmark_entry.h"
#include "components/user_data_importer/common/importer_data_types.h"
#include "components/user_data_importer/common/importer_url_row.h"
#include "crypto/aead.h"
#include "sql/database.h"
#include "sql/statement.h"
#include "url/gurl.h"

#pragma comment(lib, "crypt32.lib")

namespace elvind {

namespace {

// Database tags must be listed in Chromium's sql/histograms.xml; reusing the
// importer's tag avoids a patch to that file.
inline constexpr sql::Database::Tag kDatabaseTag{"FirefoxImporter"};

bool CanImportURL(const GURL& url) {
  return url.is_valid() && (url.SchemeIsHTTPOrHTTPS() || url.SchemeIsFile() ||
                            url.SchemeIs("ftp"));
}

// Chromium stores times as microseconds since 1601-01-01 (UTC).
base::Time FromChromiumTime(int64_t microseconds) {
  return base::Time::FromDeltaSinceWindowsEpoch(
      base::Microseconds(microseconds));
}

base::Time FromChromiumTimeString(const std::string* value) {
  int64_t microseconds = 0;
  if (!value || !base::StringToInt64(*value, &microseconds)) {
    return base::Time();
  }
  return FromChromiumTime(microseconds);
}

// Bookmarks ------------------------------------------------------------------

void AddBookmarkNodes(
    const base::ListValue& children,
    bool in_toolbar,
    std::vector<std::u16string>* path,
    std::vector<user_data_importer::ImportedBookmarkEntry>* bookmarks) {
  for (const base::Value& child_value : children) {
    const base::DictValue* child = child_value.GetIfDict();
    if (!child) {
      continue;
    }
    const std::string* type = child->FindString("type");
    const std::string* name = child->FindString("name");
    std::u16string title = name ? base::UTF8ToUTF16(*name) : std::u16string();
    if (!type) {
      continue;
    }

    if (*type == "folder") {
      const base::ListValue* grandchildren = child->FindList("children");
      if (grandchildren && !grandchildren->empty()) {
        // Folders are created when their content is added.
        path->push_back(title);
        AddBookmarkNodes(*grandchildren, in_toolbar, path, bookmarks);
        path->pop_back();
        continue;
      }
      user_data_importer::ImportedBookmarkEntry entry;
      entry.is_folder = true;
      entry.in_toolbar = in_toolbar;
      entry.title = title;
      entry.path = *path;
      entry.creation_time =
          FromChromiumTimeString(child->FindString("date_added"));
      bookmarks->push_back(entry);
    } else if (*type == "url") {
      const std::string* url = child->FindString("url");
      GURL gurl(url ? *url : std::string());
      if (!CanImportURL(gurl)) {
        continue;
      }
      user_data_importer::ImportedBookmarkEntry entry;
      entry.is_folder = false;
      entry.in_toolbar = in_toolbar;
      entry.url = gurl;
      entry.title = title;
      entry.path = *path;
      entry.creation_time =
          FromChromiumTimeString(child->FindString("date_added"));
      bookmarks->push_back(entry);
    }
  }
}

// Passwords ------------------------------------------------------------------

std::optional<std::string> DpapiDecrypt(base::span<const uint8_t> data) {
  DATA_BLOB input = {static_cast<DWORD>(data.size()),
                     const_cast<BYTE*>(data.data())};
  DATA_BLOB output = {};
  if (!::CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr, 0,
                            &output)) {
    return std::nullopt;
  }
  std::string result(reinterpret_cast<const char*>(output.pbData),
                     output.cbData);
  ::SecureZeroMemory(output.pbData, output.cbData);
  ::LocalFree(output.pbData);
  return result;
}

// The AES-256 key that encrypts the passwords of a profile, stored in the
// browser's "Local State", itself protected by Windows for the current user.
std::optional<std::string> ReadPasswordKey(const base::FilePath& profile_dir) {
  // "Local State" is in the parent folder, or in the profile folder itself
  // for browsers with a single profile.
  for (const base::FilePath& dir : {profile_dir.DirName(), profile_dir}) {
    std::string json;
    if (!base::ReadFileToString(dir.Append(L"Local State"), &json)) {
      continue;
    }
    std::optional<base::DictValue> state =
        base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
    const std::string* encoded =
        state ? state->FindStringByDottedPath("os_crypt.encrypted_key")
              : nullptr;
    std::string encrypted;
    if (!encoded || !base::Base64Decode(*encoded, &encrypted)) {
      continue;
    }
    static constexpr std::string_view kDpapiPrefix = "DPAPI";
    if (!encrypted.starts_with(kDpapiPrefix)) {
      continue;
    }
    std::optional<std::string> key = DpapiDecrypt(
        base::as_byte_span(encrypted).subspan(kDpapiPrefix.size()));
    if (key && key->size() == 32) {
      return key;
    }
  }
  return std::nullopt;
}

enum class DecryptResult { kOk, kAppBound, kFailed };

// Formats used by Chromium on Windows:
//   "v10" + 12-byte nonce + AES-256-GCM ciphertext and tag;
//   "v20": key bound to the browser's own app, unreadable by other programs;
//   no prefix: very old profiles, DPAPI only.
DecryptResult DecryptPassword(base::span<const uint8_t> data,
                              const std::optional<std::string>& key,
                              std::u16string* password) {
  static constexpr size_t kPrefixSize = 3;
  static constexpr size_t kNonceSize = 12;
  std::string_view prefix(reinterpret_cast<const char*>(data.data()),
                          std::min(data.size(), kPrefixSize));
  if (prefix == "v20") {
    return DecryptResult::kAppBound;
  }
  if (prefix == "v10" || prefix == "v11") {
    if (!key || data.size() < kPrefixSize + kNonceSize) {
      return DecryptResult::kFailed;
    }
    std::optional<std::vector<uint8_t>> plain = crypto::aead::Open(
        crypto::aead::AES_256_GCM, base::as_byte_span(*key),
        data.subspan(kPrefixSize + kNonceSize),
        data.subspan(kPrefixSize, kNonceSize), {});
    if (!plain) {
      return DecryptResult::kFailed;
    }
    *password = base::UTF8ToUTF16(
        std::string_view(reinterpret_cast<const char*>(plain->data()),
                         plain->size()));
    return DecryptResult::kOk;
  }
  std::optional<std::string> plain = DpapiDecrypt(data);
  if (!plain) {
    return DecryptResult::kFailed;
  }
  *password = base::UTF8ToUTF16(*plain);
  return DecryptResult::kOk;
}

}  // namespace

ChromiumImporter::ChromiumImporter() = default;

ChromiumImporter::~ChromiumImporter() = default;

void ChromiumImporter::StartImport(
    const user_data_importer::SourceProfile& source_profile,
    uint16_t items,
    ImporterBridge* bridge) {
  bridge_ = bridge;
  source_path_ = source_profile.source_path;
  browser_name_ = source_profile.importer_name;

  bridge_->NotifyStarted();
  if (!temp_dir_.CreateUniqueTempDir()) {
    bridge_->NotifyEnded();
    return;
  }

  // History first: favicons are kept only for URLs in history or bookmarks.
  const struct {
    user_data_importer::ImportItem item;
    void (ChromiumImporter::*import)();
  } kSteps[] = {
      {user_data_importer::HISTORY, &ChromiumImporter::ImportHistory},
      {user_data_importer::FAVORITES, &ChromiumImporter::ImportBookmarks},
      {user_data_importer::SEARCH_ENGINES,
       &ChromiumImporter::ImportSearchEngines},
      {user_data_importer::PASSWORDS, &ChromiumImporter::ImportPasswords},
  };
  for (const auto& step : kSteps) {
    if ((items & step.item) && !cancelled()) {
      bridge_->NotifyItemStarted(step.item);
      (this->*step.import)();
      bridge_->NotifyItemEnded(step.item);
    }
  }
  bridge_->NotifyEnded();
}

base::FilePath ChromiumImporter::CopyDatabase(
    const base::FilePath::StringType& name) {
  const base::FilePath source = source_path_.Append(name);
  if (!base::PathExists(source)) {
    return base::FilePath();
  }
  const base::FilePath copy = temp_dir_.GetPath().Append(name);
  if (!base::CopyFile(source, copy)) {
    LOG(WARNING) << "Cannot copy " << source << "; is the browser open?";
    return base::FilePath();
  }
  // Changes not yet written to the database itself.
  for (const wchar_t* suffix : {L"-wal", L"-journal"}) {
    const base::FilePath extra = source_path_.Append(name + suffix);
    if (base::PathExists(extra)) {
      base::CopyFile(extra, temp_dir_.GetPath().Append(name + suffix));
    }
  }
  return copy;
}

void ChromiumImporter::ImportHistory() {
  base::FilePath file = CopyDatabase(L"History");
  if (file.empty()) {
    return;
  }
  sql::Database db(kDatabaseTag);
  if (!db.Open(file)) {
    return;
  }
  sql::Statement s(db.GetUniqueStatement(
      "SELECT url, title, visit_count, typed_count, last_visit_time, hidden "
      "FROM urls WHERE hidden = 0"));
  if (!s.is_valid()) {
    return;
  }

  std::vector<user_data_importer::ImporterURLRow> rows;
  while (s.Step() && !cancelled()) {
    GURL url(s.ColumnStringView(0));
    if (!CanImportURL(url)) {
      continue;
    }
    user_data_importer::ImporterURLRow row(url);
    row.title = s.ColumnString16(1);
    row.visit_count = s.ColumnInt(2);
    row.typed_count = s.ColumnInt(3);
    row.last_visit = FromChromiumTime(s.ColumnInt64(4));
    row.hidden = s.ColumnInt(5) != 0;
    rows.push_back(row);
  }
  if (!rows.empty() && !cancelled()) {
    bridge_->SetHistoryItems(rows,
                             user_data_importer::VISIT_SOURCE_BROWSED);
  }
}

void ChromiumImporter::ImportBookmarks() {
  std::string json;
  if (!base::ReadFileToString(source_path_.Append(L"Bookmarks"), &json)) {
    return;
  }
  std::optional<base::DictValue> file =
      base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
  const base::DictValue* roots = file ? file->FindDict("roots") : nullptr;
  if (!roots) {
    return;
  }

  std::vector<user_data_importer::ImportedBookmarkEntry> bookmarks;
  // The bookmarks bar goes to Elvind's bookmarks bar. The other roots go to
  // the folder of imported bookmarks: "Other bookmarks" without a folder of
  // its own, "Mobile bookmarks" in its own folder.
  const struct {
    const char* key;
    bool in_toolbar;
    bool own_folder;
  } kRoots[] = {
      {"bookmark_bar", true, true},
      {"other", false, false},
      {"synced", false, true},
  };
  for (const auto& root_info : kRoots) {
    const base::DictValue* root = roots->FindDict(root_info.key);
    const base::ListValue* children = root ? root->FindList("children") : nullptr;
    if (!children || children->empty()) {
      continue;
    }
    std::vector<std::u16string> path;
    if (root_info.own_folder) {
      const std::string* name = root->FindString("name");
      path.push_back(name ? base::UTF8ToUTF16(*name) : std::u16string());
    }
    AddBookmarkNodes(*children, root_info.in_toolbar, &path, &bookmarks);
  }

  if (!bookmarks.empty() && !cancelled()) {
    const std::u16string folder_name =
        bridge_->GetLocalizedString(IDS_BOOKMARK_GROUP) + u" - " +
        browser_name_;
    bridge_->AddBookmarks(bookmarks, folder_name);
  }
}

void ChromiumImporter::ImportSearchEngines() {
  base::FilePath file = CopyDatabase(L"Web Data");
  if (file.empty()) {
    return;
  }
  sql::Database db(kDatabaseTag);
  if (!db.Open(file)) {
    return;
  }
  // Only the engines the user added: the built-in ones come with Elvind.
  sql::Statement s(db.GetUniqueStatement(
      "SELECT short_name, keyword, url FROM keywords "
      "WHERE prepopulate_id = 0"));
  if (!s.is_valid()) {
    return;
  }

  std::vector<user_data_importer::SearchEngineInfo> engines;
  while (s.Step() && !cancelled()) {
    std::u16string url = s.ColumnString16(2);
    // Chromium's own template parameters cannot be carried over.
    if (url.find(u"{google:") != std::u16string::npos ||
        url.find(u"{searchTerms}") == std::u16string::npos) {
      continue;
    }
    base::ReplaceSubstringsAfterOffset(&url, 0, u"{searchTerms}", u"%s");
    if (!GURL(url).SchemeIsHTTPOrHTTPS()) {
      continue;
    }
    user_data_importer::SearchEngineInfo engine;
    engine.display_name = s.ColumnString16(0);
    engine.keyword = s.ColumnString16(1);
    engine.url = url;
    engines.push_back(engine);
  }
  if (!engines.empty() && !cancelled()) {
    bridge_->SetKeywords(engines, /*unique_on_host_and_path=*/true);
  }
}

void ChromiumImporter::ImportPasswords() {
  base::FilePath file = CopyDatabase(L"Login Data");
  if (file.empty()) {
    return;
  }
  sql::Database db(kDatabaseTag);
  if (!db.Open(file)) {
    return;
  }
  sql::Statement s(db.GetUniqueStatement(
      "SELECT origin_url, action_url, username_element, username_value, "
      "password_element, password_value, signon_realm, blacklisted_by_user, "
      "scheme FROM logins"));
  if (!s.is_valid()) {
    return;
  }

  const std::optional<std::string> key = ReadPasswordKey(source_path_);
  int imported = 0;
  int app_bound = 0;
  int failed = 0;
  while (s.Step() && !cancelled()) {
    user_data_importer::ImportedPasswordForm form;
    const int scheme = s.ColumnInt(8);
    if (scheme == 0) {
      form.scheme = user_data_importer::ImportedPasswordForm::Scheme::kHtml;
    } else if (scheme == 1) {
      form.scheme = user_data_importer::ImportedPasswordForm::Scheme::kBasic;
    } else {
      continue;
    }
    form.url = GURL(s.ColumnStringView(0));
    form.action = GURL(s.ColumnStringView(1));
    form.username_element = s.ColumnString16(2);
    form.username_value = s.ColumnString16(3);
    form.password_element = s.ColumnString16(4);
    form.signon_realm = std::string(s.ColumnStringView(6));
    form.blocked_by_user = s.ColumnInt(7) != 0;
    if (!form.url.is_valid()) {
      continue;
    }

    if (!form.blocked_by_user) {
      std::vector<uint8_t> encrypted = s.ColumnBlobAsVector(5);
      switch (DecryptPassword(encrypted, key, &form.password_value)) {
        case DecryptResult::kOk:
          break;
        case DecryptResult::kAppBound:
          ++app_bound;
          continue;
        case DecryptResult::kFailed:
          ++failed;
          continue;
      }
    }
    bridge_->SetPasswordForm(form);
    ++imported;
  }
  LOG(WARNING) << "Passwords from " << base::UTF16ToUTF8(browser_name_) << ": " << imported
               << " imported, " << app_bound
               << " protected by the browser's own key, " << failed
               << " unreadable.";
}

}  // namespace elvind

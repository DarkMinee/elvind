// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef ELVIND_IMPORTER_CHROMIUM_IMPORTER_WIN_H_
#define ELVIND_IMPORTER_CHROMIUM_IMPORTER_WIN_H_

#include <stdint.h>

#include <string>

#include "base/files/file_path.h"
#include "base/files/scoped_temp_dir.h"
#include "chrome/utility/importer/importer.h"

namespace elvind {

// Imports bookmarks, history, search engines and passwords from a profile of
// a browser built on Chromium (Chrome, Edge, Brave, Vivaldi, Opera...).
// Runs in the profile import utility process.
class ChromiumImporter : public Importer {
 public:
  ChromiumImporter();
  ChromiumImporter(const ChromiumImporter&) = delete;
  ChromiumImporter& operator=(const ChromiumImporter&) = delete;

  // Importer:
  void StartImport(const user_data_importer::SourceProfile& source_profile,
                   uint16_t items,
                   ImporterBridge* bridge) override;

 private:
  ~ChromiumImporter() override;

  // Copies a database of the source profile to a temporary folder, so it can
  // be read while the other browser is open. Returns an empty path on error.
  base::FilePath CopyDatabase(const base::FilePath::StringType& name);

  void ImportHistory();
  void ImportBookmarks();
  void ImportSearchEngines();
  void ImportPasswords();

  base::FilePath source_path_;
  std::u16string browser_name_;
  base::ScopedTempDir temp_dir_;
};

}  // namespace elvind

#endif  // ELVIND_IMPORTER_CHROMIUM_IMPORTER_WIN_H_

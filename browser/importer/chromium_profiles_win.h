// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef ELVIND_IMPORTER_CHROMIUM_PROFILES_WIN_H_
#define ELVIND_IMPORTER_CHROMIUM_PROFILES_WIN_H_

#include <vector>

namespace base {
class FilePath;
}  // namespace base

namespace user_data_importer {
struct SourceProfile;
}  // namespace user_data_importer

namespace elvind {

// Adds to `profiles` one entry for every profile of the browsers built on
// Chromium installed for this user (Chrome, Edge, Brave, Vivaldi, Opera,
// Chromium). Blocks on disk access: call it where Chromium detects the
// Firefox profiles.
void DetectChromiumProfiles(
    std::vector<user_data_importer::SourceProfile>* profiles);

// Counts the saved passwords of the profile in `profile_dir` that are
// encrypted with the key bound to the browser's own app (format "v20"). The
// importer cannot read them, so the import dialog tells the user how to move
// them by hand. Blocks on disk access.
int CountAppBoundPasswords(const base::FilePath& profile_dir);

}  // namespace elvind

#endif  // ELVIND_IMPORTER_CHROMIUM_PROFILES_WIN_H_

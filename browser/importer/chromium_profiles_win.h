// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef ELVIND_IMPORTER_CHROMIUM_PROFILES_WIN_H_
#define ELVIND_IMPORTER_CHROMIUM_PROFILES_WIN_H_

#include <vector>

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

}  // namespace elvind

#endif  // ELVIND_IMPORTER_CHROMIUM_PROFILES_WIN_H_

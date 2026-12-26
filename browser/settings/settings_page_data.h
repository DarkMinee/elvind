// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef ELVIND_SETTINGS_SETTINGS_PAGE_DATA_H_
#define ELVIND_SETTINGS_SETTINGS_PAGE_DATA_H_

#include "base/values.h"

class Profile;

namespace content {
class WebUIDataSource;
}

namespace elvind::settings {

// The texts of the pages in browser/settings/page (ADR 17): each one is
// `elvindSet` plus its name there.
void AddPageStrings(content::WebUIDataSource* source);

// `defaults` plus the initial value of every setting those pages show, by
// pref. Settings that are more than one pref are under the id of their row.
base::DictValue AddPageDefaults(Profile* profile, base::DictValue defaults);

}  // namespace elvind::settings

#endif  // ELVIND_SETTINGS_SETTINGS_PAGE_DATA_H_

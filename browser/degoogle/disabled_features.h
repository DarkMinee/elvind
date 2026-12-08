// Copyright The Elvind Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// De-Google (ADR 8): Chromium features that talk to Google and that Elvind
// turns off at startup, in one list, so that each Chromium update can be
// checked against it. A feature named in --enable-features stays on, so
// any of them can be tried again without rebuilding. Header only.

#ifndef ELVIND_DEGOOGLE_DISABLED_FEATURES_H_
#define ELVIND_DEGOOGLE_DISABLED_FEATURES_H_

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "base/base_switches.h"
#include "base/command_line.h"
#include "base/strings/string_split.h"

namespace elvind::degoogle {

inline constexpr std::string_view kDisabledFeatures[] = {
    // Gemini in Chrome: assistant, its toolbar button and its agent.
    "Glic",
    "GlicRollout",
    "GlicActor",
    // Google Lens on the page and in the address bar.
    "LensOverlay",
    "LensStandalone",
    // "Help me write" in text fields.
    "Compose",
};

// Adds kDisabledFeatures to --disable-features on `command_line`, before
// the feature list is created from it.
inline void AppendDisabledFeatures(base::CommandLine& command_line) {
  std::vector<std::string> enabled;
  for (const std::string& entry :
       base::SplitString(command_line.GetSwitchValueASCII(
                             switches::kEnableFeatures),
                         ",", base::TRIM_WHITESPACE,
                         base::SPLIT_WANT_NONEMPTY)) {
    // Drop "<Trial" and ":params" suffixes, keep the feature name.
    enabled.push_back(entry.substr(0, entry.find_first_of("<:")));
  }
  std::string disabled =
      command_line.GetSwitchValueASCII(switches::kDisableFeatures);
  for (std::string_view name : kDisabledFeatures) {
    if (std::find(enabled.begin(), enabled.end(), name) != enabled.end()) {
      continue;
    }
    if (!disabled.empty()) {
      disabled += ',';
    }
    disabled += name;
  }
  command_line.AppendSwitchASCII(switches::kDisableFeatures, disabled);
}

}  // namespace elvind::degoogle

#endif  // ELVIND_DEGOOGLE_DISABLED_FEATURES_H_

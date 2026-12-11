// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The side panel button: one toolbar button that opens the side panel on the
// section used last (bookmarks at first) and closes it again. Hidden by
// default; Settings > Appearance turns it on (David, 2026-12-11).

#ifndef ELVIND_TOOLBAR_SIDE_PANEL_BUTTON_H_
#define ELVIND_TOOLBAR_SIDE_PANEL_BUTTON_H_

#include <optional>

#include "base/memory/raw_ptr.h"
#include "chrome/browser/ui/side_panel/side_panel_entry_id.h"
#include "chrome/browser/ui/views/toolbar/toolbar_button.h"
#include "components/prefs/pref_change_registrar.h"
#include "ui/base/metadata/metadata_header_macros.h"

class BrowserWindowInterface;

namespace elvind::toolbar {

class SidePanelButton : public ToolbarButton {
  METADATA_HEADER(SidePanelButton, ToolbarButton)

 public:
  explicit SidePanelButton(BrowserWindowInterface* browser);
  SidePanelButton(const SidePanelButton&) = delete;
  SidePanelButton& operator=(const SidePanelButton&) = delete;
  ~SidePanelButton() override;

  // ToolbarButton:
  void UpdateIcon() override;

 private:
  void OnPressed();
  void UpdateVisibility();

  raw_ptr<BrowserWindowInterface> browser_;
  PrefChangeRegistrar pref_change_registrar_;
  std::optional<SidePanelEntryId> last_entry_;
};

}  // namespace elvind::toolbar

#endif  // ELVIND_TOOLBAR_SIDE_PANEL_BUTTON_H_

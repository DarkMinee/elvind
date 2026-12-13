// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/toolbar/side_panel_button.h"

#include "base/functional/bind.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/side_panel/side_panel_enums.h"
#include "chrome/browser/ui/side_panel/side_panel_ui.h"
#include "chrome/grit/generated_resources.h"
#include "components/prefs/pref_service.h"
#include "elvind/toolbar/address_bar_width.h"
#include "elvind/toolbar/appear.h"
#include "cc/paint/paint_flags.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/image/canvas_image_source.h"
#include "ui/views/accessibility/view_accessibility.h"

namespace elvind::toolbar {

namespace {

// A window outline with its right part set apart: the side panel.
class PanelImageSource : public gfx::CanvasImageSource {
 public:
  PanelImageSource(int size, SkColor color)
      : gfx::CanvasImageSource(gfx::Size(size, size)), color_(color) {}

  void Draw(gfx::Canvas* canvas) override {
    const float s = size().width();
    const float stroke = std::max(1.5f, s / 12.f);
    gfx::RectF frame(s * 0.12f, s * 0.2f, s * 0.76f, s * 0.6f);
    frame.Inset(stroke / 2);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(color_);
    flags.setStyle(cc::PaintFlags::kStroke_Style);
    flags.setStrokeWidth(stroke);
    canvas->DrawRoundRect(frame, s * 0.12f, flags);
    // The panel: the right third, filled.
    flags.setStyle(cc::PaintFlags::kFill_Style);
    gfx::RectF panel(frame.x() + frame.width() * 0.62f, frame.y(),
                     frame.width() * 0.38f, frame.height());
    canvas->DrawRoundRect(panel, s * 0.08f, flags);
  }

 private:
  const SkColor color_;
};

}  // namespace

SidePanelButton::SidePanelButton(BrowserWindowInterface* browser)
    : ToolbarButton(base::BindRepeating(&SidePanelButton::OnPressed,
                                        base::Unretained(this))),
      browser_(browser) {
  SetTooltipText(l10n_util::GetStringUTF16(IDS_TOOLTIP_SIDE_PANEL_SHOW));
  GetViewAccessibility().SetName(
      l10n_util::GetStringUTF16(IDS_TOOLTIP_SIDE_PANEL_SHOW));
  pref_change_registrar_.Init(browser_->GetProfile()->GetPrefs());
  pref_change_registrar_.Add(
      kSidePanelButtonPref,
      base::BindRepeating(&SidePanelButton::UpdateVisibility,
                          base::Unretained(this)));
  UpdateVisibility();
}

SidePanelButton::~SidePanelButton() = default;

void SidePanelButton::UpdateVisibility() {
  SetShown(this, browser_->GetProfile()->GetPrefs()->GetBoolean(
                     kSidePanelButtonPref));
}

void SidePanelButton::UpdateIcon() {
  if (!GetColorProvider()) {
    return;
  }
  ui::ImageModel image =
      ui::ImageModel::FromImageSkia(gfx::CanvasImageSource::MakeImageSkia<
                                    PanelImageSource>(
          GetIconSize(), GetForegroundColor(ButtonState::STATE_NORMAL)));
  for (auto state : kButtonStates) {
    SetImageModel(state, image);
  }
}

void SidePanelButton::OnPressed() {
  SidePanelUI* side_panel = SidePanelUI::From(browser_);
  if (!side_panel) {
    return;
  }
  if (side_panel->IsSidePanelShowing()) {
    last_entry_ = side_panel->GetCurrentEntryId();
    side_panel->Close();
    return;
  }
  side_panel->Show(last_entry_.value_or(SidePanelEntryId::kBookmarks),
                   SidePanelOpenTrigger::kToolbarButton);
}

BEGIN_METADATA(SidePanelButton)
END_METADATA

}  // namespace elvind::toolbar

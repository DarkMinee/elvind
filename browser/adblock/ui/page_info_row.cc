// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/adblock/ui/page_info_row.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/views/chrome_layout_provider.h"
#include "chrome/grit/generated_resources.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_contents.h"
#include "elvind/adblock/adblock_prefs.h"  // nogncheck
#include "elvind/adblock/adblock_tab_helper.h"  // nogncheck
#include "elvind/adblock/ui/shield_button.h"  // nogncheck
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/button/toggle_button.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/box_layout_view.h"
#include "ui/views/style/typography.h"

namespace elvind::adblock {

namespace {

constexpr int kIconSize = 20;

class PageInfoRow : public views::BoxLayoutView {
  METADATA_HEADER(PageInfoRow, views::BoxLayoutView)

 public:
  explicit PageInfoRow(content::WebContents* web_contents)
      : web_contents_(web_contents->GetWeakPtr()) {
    AdblockTabHelper* helper = AdblockTabHelper::FromWebContents(web_contents);
    const bool on = helper->IsBlockingEnabled();

    ChromeLayoutProvider* layout = ChromeLayoutProvider::Get();
    SetInsideBorderInsets(
        layout->GetInsetsMetric(INSETS_PAGE_INFO_HOVER_BUTTON));
    SetBetweenChildSpacing(
        layout->GetDistanceMetric(DISTANCE_RICH_HOVER_BUTTON_ICON_HORIZONTAL));
    SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kCenter);

    icon_ = AddChildView(std::make_unique<views::ImageView>());

    auto* text = AddChildView(std::make_unique<views::BoxLayoutView>());
    text->SetOrientation(views::BoxLayout::Orientation::kVertical);
    SetFlexForView(text, 1);
    auto* title = text->AddChildView(std::make_unique<views::Label>(
        l10n_util::GetStringUTF16(IDS_ELVIND_ADBLOCK_TITLE),
        views::style::CONTEXT_LABEL, views::style::STYLE_BODY_3_MEDIUM));
    title->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    auto* count = text->AddChildView(std::make_unique<views::Label>(
        l10n_util::GetPluralStringFUTF16(IDS_ELVIND_ADBLOCK_BLOCKED_COUNT,
                                         on ? helper->blocked_count() : 0),
        views::style::CONTEXT_LABEL, views::style::STYLE_BODY_4));
    count->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    count->SetEnabledColor(ui::kColorLabelForegroundSecondary);

    toggle_ = AddChildView(std::make_unique<views::ToggleButton>(
        base::BindRepeating(&PageInfoRow::OnToggle, base::Unretained(this))));
    toggle_->SetIsOn(on);
    toggle_->GetViewAccessibility().SetName(
        l10n_util::GetStringUTF16(IDS_ELVIND_ADBLOCK_BLOCK_ON_SITE));
    toggle_->SetTooltipText(
        l10n_util::GetStringUTF16(IDS_ELVIND_ADBLOCK_BLOCK_ON_SITE));
  }

  // views::View:
  void OnThemeChanged() override {
    views::BoxLayoutView::OnThemeChanged();
    UpdateIcon();
  }

 private:
  void UpdateIcon() {
    if (!GetColorProvider()) {
      return;
    }
    icon_->SetImage(ui::ImageModel::FromImageSkia(CreateShieldImage(
        kIconSize, toggle_->GetIsOn(),
        GetColorProvider()->GetColor(ui::kColorIcon))));
  }

  void OnToggle() {
    UpdateIcon();
    if (!web_contents_) {
      return;
    }
    if (auto* helper = AdblockTabHelper::FromWebContents(web_contents_.get())) {
      helper->SetBlockingEnabledForSite(toggle_->GetIsOn());
    }
  }

  base::WeakPtr<content::WebContents> web_contents_;
  raw_ptr<views::ImageView> icon_ = nullptr;
  raw_ptr<views::ToggleButton> toggle_ = nullptr;
};

BEGIN_METADATA(PageInfoRow)
END_METADATA

}  // namespace

std::unique_ptr<views::View> CreatePageInfoRow(
    content::WebContents* web_contents) {
  if (!web_contents ||
      !web_contents->GetLastCommittedURL().SchemeIsHTTPOrHTTPS() ||
      !AdblockTabHelper::FromWebContents(web_contents)) {
    return nullptr;
  }
  Profile* profile =
      Profile::FromBrowserContext(web_contents->GetBrowserContext());
  if (!profile->GetPrefs()->GetBoolean(kEnabledPref)) {
    return nullptr;
  }
  return std::make_unique<PageInfoRow>(web_contents);
}

}  // namespace elvind::adblock

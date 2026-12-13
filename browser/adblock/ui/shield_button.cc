// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/toolbar/appear.h"
#include "elvind/adblock/ui/shield_button.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/chrome_pages.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/grit/generated_resources.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_contents.h"
#include "elvind/adblock/adblock_prefs.h"
#include "elvind/motion/motion.h"
#include "elvind/motion/motion_tokens.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkPathBuilder.h"
#include "cc/paint/paint_flags.h"
#include "cc/paint/paint_shader.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/paint_recorder.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/image/canvas_image_source.h"
#include "ui/gfx/text_utils.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/controls/button/toggle_button.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/link.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/box_layout_view.h"
#include "ui/views/layout/flex_layout_view.h"
#include "ui/views/paint_info.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/widget/widget.h"

namespace elvind::adblock {

namespace {

// The "Elio" gradient: violet to peach.
constexpr SkColor kGradientStart = SkColorSetRGB(0x8B, 0x5C, 0xF6);
constexpr SkColor kGradientEnd = SkColorSetRGB(0xFF, 0xA9, 0x85);

constexpr int kHideCommand = 1;

// The shield outline in a 24×24 box, as in the design.
SkPath ShieldPath(float scale) {
  SkPathBuilder b;
  b.moveTo(12 * scale, 2.8f * scale);
  b.lineTo(19.2f * scale, 5.6f * scale);
  b.lineTo(19.2f * scale, 11.4f * scale);
  b.cubicTo(19.2f * scale, 15.9f * scale, 16.2f * scale, 19.4f * scale,
            12 * scale, 21 * scale);
  b.cubicTo(7.8f * scale, 19.4f * scale, 4.8f * scale, 15.9f * scale,
            4.8f * scale, 11.4f * scale);
  b.lineTo(4.8f * scale, 5.6f * scale);
  b.close();
  return b.detach();
}

class ShieldImageSource : public gfx::CanvasImageSource {
 public:
  ShieldImageSource(int size, bool on, SkColor off_color)
      : gfx::CanvasImageSource(gfx::Size(size, size)),
        size_(size),
        on_(on),
        off_color_(off_color) {}

  void Draw(gfx::Canvas* canvas) override {
    const float scale = size_ / 24.f;
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setStyle(cc::PaintFlags::kStroke_Style);
    flags.setStrokeWidth(2.1f * scale);
    flags.setStrokeJoin(cc::PaintFlags::kRound_Join);
    flags.setStrokeCap(cc::PaintFlags::kRound_Cap);
    if (on_) {
      SkPoint points[] = {{5 * scale, 3 * scale}, {19 * scale, 21 * scale}};
      SkColor4f colors[] = {SkColor4f::FromColor(kGradientStart),
                            SkColor4f::FromColor(kGradientEnd)};
      flags.setShader(cc::PaintShader::MakeLinearGradient(
          points, colors, nullptr, 2, SkTileMode::kClamp));
    } else {
      flags.setColor(off_color_);
    }
    canvas->DrawPath(ShieldPath(scale), flags);
    if (!on_) {
      canvas->DrawLine(gfx::PointF(4.5f * scale, 3.5f * scale),
                       gfx::PointF(19.5f * scale, 20.5f * scale), flags);
    }
  }

 private:
  const int size_;
  const bool on_;
  const SkColor off_color_;
};

// The contents of the small panel that opens from the shield.
class ShieldPanel : public views::View {
 public:
  ShieldPanel(BrowserWindowInterface* browser, AdblockTabHelper* helper) : browser_(browser) {
    SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kVertical, gfx::Insets(), 12));

    content::WebContents* contents =
        browser->GetTabStripModel()->GetActiveWebContents();
    const GURL& url = contents->GetLastCommittedURL();
    const bool web_page = url.SchemeIsHTTPOrHTTPS();

    auto* host = AddChildView(std::make_unique<views::Label>(
        web_page ? base::UTF8ToUTF16(url.host()) : std::u16string()));
    host->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    host->SetTextStyle(views::style::STYLE_EMPHASIZED);
    host->SetVisible(web_page);

    auto* row = AddChildView(std::make_unique<views::BoxLayoutView>());
    row->SetBetweenChildSpacing(16);
    auto* toggle_label = row->AddChildView(std::make_unique<views::Label>(
        l10n_util::GetStringUTF16(IDS_ELVIND_ADBLOCK_BLOCK_ON_SITE)));
    toggle_label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    row->SetFlexForView(toggle_label, 1);
    auto* toggle = row->AddChildView(std::make_unique<views::ToggleButton>(
        base::BindRepeating(&ShieldPanel::OnToggle, base::Unretained(this))));
    toggle->SetIsOn(helper && helper->IsBlockingEnabled());
    toggle->SetEnabled(web_page && helper);
    toggle->GetViewAccessibility().SetName(*toggle_label);
    toggle_ = toggle;
    row->SetVisible(web_page);

    auto* count = AddChildView(std::make_unique<views::Label>(
        l10n_util::GetPluralStringFUTF16(IDS_ELVIND_ADBLOCK_BLOCKED_COUNT,
                                         helper ? helper->blocked_count() : 0)));
    count->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    count->SetTextStyle(views::style::STYLE_SECONDARY);

    auto* link = AddChildView(std::make_unique<views::Link>(
        l10n_util::GetStringUTF16(IDS_ELVIND_ADBLOCK_SETTINGS_LINK)));
    link->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    link->SetCallback(base::BindRepeating(&ShieldPanel::OnSettings,
                                          base::Unretained(this)));
  }

 private:
  void OnToggle() {
    content::WebContents* contents =
        browser_->GetTabStripModel()->GetActiveWebContents();
    if (auto* helper = AdblockTabHelper::FromWebContents(contents)) {
      helper->SetBlockingEnabledForSite(toggle_->GetIsOn());
    }
  }

  void OnSettings() {
    chrome::ShowSettingsSubPage(browser_, "privacy");
    GetWidget()->Close();
  }

  raw_ptr<BrowserWindowInterface> browser_;
  raw_ptr<views::ToggleButton> toggle_ = nullptr;
};

}  // namespace

gfx::ImageSkia CreateShieldImage(int size, bool on, SkColor off_color) {
  return gfx::CanvasImageSource::MakeImageSkia<ShieldImageSource>(size, on,
                                                                  off_color);
}

ShieldButton::ShieldButton(BrowserWindowInterface* browser)
    : ToolbarButton(base::BindRepeating(&ShieldButton::OnPressed,
                                        base::Unretained(this)),
                    std::make_unique<ui::SimpleMenuModel>(this),
                    browser->GetTabStripModel(),
                    /*trigger_menu_on_long_press=*/false),
      browser_(browser) {
  SetTooltipText(l10n_util::GetStringUTF16(IDS_ELVIND_ADBLOCK_TITLE));
  GetViewAccessibility().SetName(
      l10n_util::GetStringUTF16(IDS_ELVIND_ADBLOCK_TITLE));
  // Right click: "Hide from toolbar".
  static_cast<ui::SimpleMenuModel*>(menu_model())
      ->AddItemWithStringId(kHideCommand, IDS_ELVIND_ADBLOCK_HIDE_SHIELD);

  PrefService* prefs = browser_->GetProfile()->GetPrefs();
  pref_change_registrar_.Init(prefs);
  for (const char* pref : {kEnabledPref, kShowShieldPref, kShowCountPref,
                           kAllowedSitesPref}) {
    pref_change_registrar_.Add(
        pref,
        base::BindRepeating(&ShieldButton::Update, base::Unretained(this)));
  }
  browser_->GetTabStripModel()->AddObserver(this);
  ObserveActiveTab();
  Update();
}

ShieldButton::~ShieldButton() = default;

AdblockTabHelper* ShieldButton::GetActiveHelper() {
  content::WebContents* contents =
      browser_->GetTabStripModel()->GetActiveWebContents();
  return contents ? AdblockTabHelper::FromWebContents(contents) : nullptr;
}

void ShieldButton::ObserveActiveTab() {
  helper_observation_.Reset();
  if (AdblockTabHelper* helper = GetActiveHelper()) {
    helper_observation_.Observe(helper);
  }
}

void ShieldButton::Update() {
  PrefService* prefs = browser_->GetProfile()->GetPrefs();
  toolbar::SetShown(this, prefs->GetBoolean(kShowShieldPref));
  AdblockTabHelper* helper = GetActiveHelper();
  blocking_on_ = helper ? helper->IsBlockingEnabled()
                        : prefs->GetBoolean(kEnabledPref);
  count_ = (helper && blocking_on_ && prefs->GetBoolean(kShowCountPref))
               ? helper->blocked_count()
               : 0;
  // The first block on a page: the ring of light (not when switching tabs).
  const int blocked = (helper && blocking_on_) ? helper->blocked_count() : 0;
  if (helper == flash_helper_ && flash_count_ == 0 && blocked > 0 &&
      GetVisible() && elvind::motion::ShouldAnimate()) {
    flash_.SetDuration(base::Milliseconds(600));
    flash_.Start();
  }
  flash_helper_ = helper;
  flash_count_ = blocked;
  UpdateIcon();
  SchedulePaint();
}

void ShieldButton::UpdateIcon() {
  if (!GetColorProvider()) {
    return;
  }
  const int size = GetIconSize();
  const SkColor off_color = GetForegroundColor(ButtonState::STATE_NORMAL);
  ui::ImageModel image = ui::ImageModel::FromImageSkia(
      CreateShieldImage(size, blocking_on_, off_color));
  for (auto state : kButtonStates) {
    SetImageModel(state, image);
  }
}

void ShieldButton::PaintChildren(const views::PaintInfo& paint_info) {
  ToolbarButton::PaintChildren(paint_info);
  if (count_ <= 0 && !flash_.is_animating()) {
    return;
  }
  ui::PaintRecorder recorder(paint_info.context(),
                             paint_info.paint_recording_size(),
                             paint_info.paint_recording_scale_x(),
                             paint_info.paint_recording_scale_y(), nullptr);
  gfx::Canvas* canvas = recorder.canvas();

  if (flash_.is_animating()) {
    // A ring of light that leaves the shield and fades.
    const double t = flash_.GetCurrentValue();
    const double e = gfx::Tween::CalculateValue(elvind::motion::kSoftTween, t);
    const gfx::RectF icon(image_container_view()->bounds());
    const gfx::PointF c = icon.CenterPoint();
    const float from = icon.width() / 2;
    const float to = std::min(width(), height()) / 2.0f - 1;
    const float r = static_cast<float>(from + (to - from) * e);
    cc::PaintFlags ring;
    ring.setAntiAlias(true);
    ring.setStyle(cc::PaintFlags::kStroke_Style);
    ring.setStrokeWidth(static_cast<float>(2 - 1.2 * e));
    const SkColor4f colors[] = {
        SkColor4f::FromColor(elvind::motion::kElioViolet),
        SkColor4f::FromColor(elvind::motion::kElioPeach)};
    const SkPoint points[] = {SkPoint::Make(c.x() - r, c.y() - r),
                              SkPoint::Make(c.x() + r, c.y() + r)};
    ring.setShader(cc::PaintShader::MakeLinearGradient(
        points, colors, nullptr, 2, SkTileMode::kClamp));
    ring.setAlphaf(static_cast<float>(1 - t));
    canvas->DrawCircle(c, r, ring);
  }
  if (count_ <= 0) {
    return;
  }

  std::u16string text =
      count_ > 99 ? u"99+" : base::NumberToString16(count_);
  gfx::FontList font = gfx::FontList().DeriveWithSizeDelta(-3).DeriveWithWeight(
      gfx::Font::Weight::BOLD);
  const int text_width = gfx::GetStringWidth(text, font);
  const int height = 14;
  const int width = std::max(height, text_width + 6);
  const gfx::Rect icon = image_container_view()->bounds();
  gfx::Rect badge(icon.right() - width + 6, icon.bottom() - height + 4, width,
                  height);

  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setColor(SkColorSetRGB(0x6D, 0x4A, 0xE0));
  canvas->DrawRoundRect(badge, height / 2, flags);
  canvas->DrawStringRectWithFlags(text, font, SK_ColorWHITE, badge,
                                  gfx::Canvas::TEXT_ALIGN_CENTER);
}

void ShieldButton::AnimationProgressed(const gfx::Animation* animation) {
  if (animation != &flash_) {
    ToolbarButton::AnimationProgressed(animation);
    return;
  }
  SchedulePaint();
}

void ShieldButton::AnimationEnded(const gfx::Animation* animation) {
  if (animation != &flash_) {
    ToolbarButton::AnimationEnded(animation);
    return;
  }
  SchedulePaint();
}

void ShieldButton::OnAdblockStateChanged() {
  Update();
}

void ShieldButton::OnTabStripModelChanged(
    TabStripModel* tab_strip_model,
    const TabStripModelChange& change,
    const TabStripSelectionChange& selection) {
  if (selection.active_tab_changed() ||
      change.type() == TabStripModelChange::kReplaced) {
    ObserveActiveTab();
    Update();
  }
}

bool ShieldButton::OnMousePressed(const ui::MouseEvent& event) {
  // The panel closes when the window under it is pressed, so it may be gone
  // already.
  closing_click_ =
      event.IsOnlyLeftMouseButton() &&
      (bubble_widget_ || base::TimeTicks::Now() - bubble_closed_at_ <
                             base::Milliseconds(200));
  if (!closing_click_) {
    return ToolbarButton::OnMousePressed(event);
  }
  if (bubble_widget_) {
    bubble_widget_->Close();
  }
  return true;
}

bool ShieldButton::OnMouseDragged(const ui::MouseEvent& event) {
  return closing_click_ || ToolbarButton::OnMouseDragged(event);
}

void ShieldButton::OnMouseReleased(const ui::MouseEvent& event) {
  if (closing_click_) {
    closing_click_ = false;
    return;
  }
  ToolbarButton::OnMouseReleased(event);
}

void ShieldButton::OnPressed() {
  if (bubble_widget_) {
    bubble_widget_->Close();
    return;
  }
  auto bubble = std::make_unique<views::BubbleDialogDelegate>(
      this, views::BubbleBorder::TOP_RIGHT);
  bubble->SetButtons(static_cast<int>(ui::mojom::DialogButton::kNone));
  bubble->SetShowCloseButton(true);
  bubble->set_fixed_width(320);
  bubble->SetTitle(l10n_util::GetStringUTF16(IDS_ELVIND_ADBLOCK_TITLE));
  bubble->SetContentsView(
      std::make_unique<ShieldPanel>(browser_.get(), GetActiveHelper()));
  bubble_delegate_ = std::move(bubble);
  bubble_widget_ = views::BubbleDialogDelegate::CreateBubble(
      bubble_delegate_.get(),
      base::BindOnce(&ShieldButton::OnBubbleClosed,
                     weak_factory_.GetWeakPtr()));
  bubble_widget_->Show();
}

void ShieldButton::OnBubbleClosed(views::Widget::ClosedReason reason) {
  bubble_closed_at_ = base::TimeTicks::Now();
  // The widget is still on the stack: delete it, then its delegate, later.
  base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
      FROM_HERE, std::move(bubble_widget_));
  base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
      FROM_HERE, std::move(bubble_delegate_));
}

void ShieldButton::ExecuteCommand(int command_id, int event_flags) {
  if (command_id == kHideCommand) {
    HideFromToolbar();
  }
}

void ShieldButton::HideFromToolbar() {
  browser_->GetProfile()->GetPrefs()->SetBoolean(kShowShieldPref, false);
}

BEGIN_METADATA(ShieldButton)
END_METADATA

}  // namespace elvind::adblock

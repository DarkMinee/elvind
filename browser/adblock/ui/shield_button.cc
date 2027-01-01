// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/toolbar/appear.h"
#include "elvind/adblock/ui/shield_button.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/i18n/case_conversion.h"
#include "base/i18n/number_formatting.h"
#include "base/scoped_observation.h"
#include "base/strings/string_util.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/content_settings/cookie_settings_factory.h"
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "components/content_settings/core/browser/cookie_settings.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/favicon/content/content_favicon_driver.h"
#include "components/vector_icons/vector_icons.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/models/combobox_model.h"
#include "ui/base/models/simple_combobox_model.h"
#include "ui/color/color_id.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/scoped_layer_animation_settings.h"
#include "ui/gfx/animation/slide_animation.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/transform_util.h"
#include "ui/views/background.h"
#include "ui/views/controls/button/md_text_button.h"
#include "ui/views/controls/combobox/combobox.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/separator.h"
#include "ui/views/layout/table_layout.h"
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
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/reload_type.h"
#include "content/public/browser/web_contents.h"
#include "elvind/adblock/adblock_prefs.h"
#include "elvind/motion/cpu_paint.h"
#include "elvind/motion/motion.h"
#include "elvind/motion/motion_tokens.h"
#include "elvind/motion/widget_motion.h"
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
#include "ui/gfx/geometry/rect_conversions.h"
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
    if (on_) {
      // On the CPU, for the gradient: the shield is there from the first frame.
      elvind::motion::PaintOnCpu(
          canvas, gfx::Rect(size_, size_), [&](gfx::Canvas* memory) {
            memory->DrawPath(ShieldPath(scale), flags);
          });
    } else {
      canvas->DrawPath(ShieldPath(scale), flags);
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
// A switch whose knob moves like a drop (ADR 10, "goccia rifinita"): its
// front edge leaves first, so halfway it is longer and flatter; the Elio
// gradient fills the track behind it.
class DropToggle : public views::Button {
  METADATA_HEADER(DropToggle, views::Button)

 public:
  explicit DropToggle(base::RepeatingClosure on_change)
      : views::Button(base::BindRepeating(&DropToggle::Flip,
                                          base::Unretained(this))),
        on_change_(std::move(on_change)) {
    slide_.SetSlideDuration(base::Milliseconds(400));
    slide_.SetTweenType(gfx::Tween::LINEAR);
    SetFocusBehavior(FocusBehavior::ALWAYS);
    GetViewAccessibility().SetRole(ax::mojom::Role::kSwitch);
    SetIsOn(false);
  }

  void SetIsOn(bool on, bool animate = false) {
    on_ = on;
    GetViewAccessibility().SetCheckedState(
        on ? ax::mojom::CheckedState::kTrue : ax::mojom::CheckedState::kFalse);
    if (animate && elvind::motion::ShouldAnimate()) {
      on ? slide_.Show() : slide_.Hide();
    } else {
      slide_.Reset(on ? 1 : 0);
    }
    SchedulePaint();
  }
  bool is_on() const { return on_; }

  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(40, 22);
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const gfx::RectF track(0, (height() - 22) / 2.0f, 40, 22);
    const float r = track.height() / 2;
    const double t = slide_.GetCurrentValue();
    const double e = gfx::Tween::CalculateValue(elvind::motion::kDropTween, t);
    const bool dark = color_utils::IsDark(
        GetColorProvider()->GetColor(ui::kColorDialogBackground));
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(GetEnabled() ? (dark ? SkColorSetRGB(0x55, 0x55, 0x5F)
                                        : SkColorSetRGB(0xC9, 0xC7, 0xD3))
                                : (dark ? SkColorSetRGB(0x3E, 0x3E, 0x46)
                                        : SkColorSetRGB(0xE2, 0xE1, 0xE8)));
    canvas->DrawRoundRect(track, r, flags);

    // The knob: 16 px, 3 px from the edges.
    const float kr = 8;
    const float x0 = track.x() + 3 + kr;
    const float x1 = track.right() - 3 - kr;
    const float cx = static_cast<float>(x0 + (x1 - x0) * e);
    const float stretch = static_cast<float>(std::sin(t * M_PI));
    const float length = 2 * kr * (1 + 0.7f * stretch);
    const float thick = 2 * kr * (1 - 0.12f * stretch);
    // The front edge leads: the knob leans toward where it goes.
    const float dir = slide_.IsShowing() ? 1 : -1;
    const float lead = (length - 2 * kr) * 0.3f * dir;
    gfx::RectF knob(cx + lead - length / 2, track.CenterPoint().y() - thick / 2,
                    length, thick);
    knob.set_x(std::clamp(knob.x(), track.x() + 3, track.right() - 3 - length));

    // The gradient fills the track up to the knob's back edge, then all of
    // it once on.
    if (e > 0) {
      cc::PaintFlags fill;
      fill.setAntiAlias(true);
      const SkPoint points[] = {SkPoint::Make(track.x(), 0),
                                SkPoint::Make(track.right(), 0)};
      const SkColor4f colors[] = {SkColor4f::FromColor(kGradientStart),
                                  SkColor4f::FromColor(kGradientEnd)};
      fill.setShader(cc::PaintShader::MakeLinearGradient(
          points, colors, nullptr, 2, SkTileMode::kClamp));
      fill.setAlphaf(static_cast<float>(std::min(1.0, e * 1.4)) *
                     (GetEnabled() ? 1.f : 0.45f));
      gfx::RectF filled = track;
      filled.set_width(std::max(2 * r, knob.right() + 3 - track.x()));
      canvas->DrawRoundRect(filled, r, fill);
    }
    cc::PaintFlags knob_flags;
    knob_flags.setAntiAlias(true);
    knob_flags.setColor(GetEnabled() ? SK_ColorWHITE
                                     : SkColorSetA(SK_ColorWHITE, 0x99));
    canvas->DrawRoundRect(knob, thick / 2, knob_flags);

    if (HasFocus()) {
      cc::PaintFlags ring;
      ring.setAntiAlias(true);
      ring.setStyle(cc::PaintFlags::kStroke_Style);
      ring.setStrokeWidth(2);
      ring.setColor(kGradientStart);
      gfx::RectF outer = track;
      outer.Inset(-2);
      canvas->DrawRoundRect(outer, r + 2, ring);
    }
  }

  void AnimationProgressed(const gfx::Animation* animation) override {
    SchedulePaint();
  }
  void AnimationEnded(const gfx::Animation* animation) override {
    SchedulePaint();
  }

 private:
  void Flip() {
    SetIsOn(!on_, /*animate=*/true);
    on_change_.Run();
  }

  bool on_ = false;
  gfx::SlideAnimation slide_{this};
  base::RepeatingClosure on_change_;
};

BEGIN_METADATA(DropToggle)
END_METADATA

// The number of blocked items, large, filled with the Elio gradient.
class GradientNumber : public views::View {
  METADATA_HEADER(GradientNumber, views::View)

 public:
  GradientNumber()
      : font_(gfx::FontList()
                  .DeriveWithSizeDelta(15)
                  .DeriveWithWeight(gfx::Font::Weight::SEMIBOLD)) {}

  void SetNumber(int number) {
    text_ = base::FormatNumber(number);
    PreferredSizeChanged();
    SchedulePaint();
  }

  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(gfx::GetStringWidth(text_, font_) + 2,
                     font_.GetHeight());
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const gfx::Rect bounds = GetLocalBounds();
    canvas->SaveLayerAlpha(255);
    canvas->DrawStringRect(text_, font_, SK_ColorWHITE, bounds);
    cc::PaintFlags flags;
    flags.setBlendMode(SkBlendMode::kSrcIn);
    const SkPoint points[] = {SkPoint::Make(bounds.x(), 0),
                              SkPoint::Make(bounds.right(), 0)};
    const SkColor4f colors[] = {
        SkColor4f::FromColor(SkColorSetRGB(0xA7, 0x8B, 0xFA)),
        SkColor4f::FromColor(kGradientEnd)};
    flags.setShader(cc::PaintShader::MakeLinearGradient(
        points, colors, nullptr, 2, SkTileMode::kClamp));
    canvas->DrawRect(gfx::RectF(bounds), flags);
    canvas->Restore();
  }

 private:
  const gfx::FontList font_;
  std::u16string text_ = u"0";
};

BEGIN_METADATA(GradientNumber)
END_METADATA

// The advanced options: they unroll under their row and fold back up, and
// the panel grows and shrinks with them.
class UnrollSection : public views::View, public gfx::AnimationDelegate {
  METADATA_HEADER(UnrollSection, views::View)

 public:
  UnrollSection() {
    content_ = AddChildView(std::make_unique<views::BoxLayoutView>());
    content_->SetOrientation(views::BoxLayout::Orientation::kVertical);
    content_->SetBetweenChildSpacing(10);
    content_->SetInsideBorderInsets(gfx::Insets::TLBR(2, 0, 4, 0));
    slide_.SetTweenType(elvind::motion::kSoftTween);
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    layer()->SetMasksToBounds(true);
    SetVisible(false);
  }

  views::BoxLayoutView* content() { return content_; }
  bool is_open() const { return open_; }

  void SetOpen(bool open) {
    open_ = open;
    if (open) {
      SetVisible(true);
    }
    if (!elvind::motion::ShouldAnimate()) {
      slide_.Reset(open ? 1 : 0);
      Grow();
      SetVisible(open);
      return;
    }
    slide_.SetSlideDuration(base::Milliseconds(open ? 300 : 260));
    open ? slide_.Show() : slide_.Hide();
  }

  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    const gfx::Size full = content_->GetPreferredSize(available_size);
    return gfx::Size(full.width(),
                     static_cast<int>(full.height() *
                                      slide_.GetCurrentValue() + 0.5));
  }

  void Layout(PassKey) override {
    content_->SetBounds(0, 0, width(),
                        content_->GetHeightForWidth(width()));
  }

  void AnimationProgressed(const gfx::Animation* animation) override {
    Grow();
  }
  void AnimationEnded(const gfx::Animation* animation) override {
    Grow();
    if (!open_) {
      SetVisible(false);
    }
  }

 private:
  void Grow() {
    PreferredSizeChanged();
    if (GetWidget()) {
      if (auto* bubble =
              GetWidget()->widget_delegate()->AsBubbleDialogDelegate()) {
        bubble->SizeToContents();
      }
    }
  }

  bool open_ = false;
  raw_ptr<views::BoxLayoutView> content_;
  gfx::SlideAnimation slide_{this};
};

BEGIN_METADATA(UnrollSection)
END_METADATA

// The row that opens the advanced options: violet text and an arrow that
// turns.
class AdvancedButton : public views::Button {
  METADATA_HEADER(AdvancedButton, views::Button)

 public:
  explicit AdvancedButton(PressedCallback callback)
      : views::Button(std::move(callback)) {
    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal, gfx::Insets::VH(4, 0), 8));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);
    label_ = AddChildView(std::make_unique<views::Label>(
        l10n_util::GetStringUTF16(IDS_ELVIND_ADBLOCK_ADVANCED)));
    label_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    layout->SetFlexForView(label_, 1);
    chevron_ = AddChildView(std::make_unique<views::ImageView>());
    chevron_->SetPaintToLayer();
    chevron_->layer()->SetFillsBoundsOpaquely(false);
    GetViewAccessibility().SetName(std::u16string(label_->GetText()));
    GetViewAccessibility().SetIsCollapsed();
    SetFocusBehavior(FocusBehavior::ALWAYS);
  }

  void SetOpen(bool open) {
    if (open) {
      GetViewAccessibility().SetIsExpanded();
    } else {
      GetViewAccessibility().SetIsCollapsed();
    }
    const gfx::Rect b = chevron_->GetLocalBounds();
    gfx::Transform rotate;
    if (open) {
      rotate = gfx::TransformAboutPivot(gfx::PointF(b.CenterPoint()),
                                        gfx::Transform::Make180degRotation());
    }
    ui::ScopedLayerAnimationSettings settings(
        chevron_->layer()->GetAnimator());
    settings.SetTransitionDuration(elvind::motion::ShouldAnimate()
                                       ? base::Milliseconds(260)
                                       : base::TimeDelta());
    settings.SetTweenType(elvind::motion::kSoftTween);
    chevron_->layer()->SetTransform(rotate);
  }

  void OnThemeChanged() override {
    views::Button::OnThemeChanged();
    const bool dark = color_utils::IsDark(
        GetColorProvider()->GetColor(ui::kColorDialogBackground));
    const SkColor color =
        dark ? SkColorSetRGB(0xC4, 0xB5, 0xFD) : SkColorSetRGB(0x6D, 0x4A, 0xE0);
    label_->SetEnabledColor(color);
    chevron_->SetImage(ui::ImageModel::FromVectorIcon(
        vector_icons::kKeyboardArrowDownIcon, color, 18));
  }

 private:
  raw_ptr<views::Label> label_;
  raw_ptr<views::ImageView> chevron_;
};

BEGIN_METADATA(AdvancedButton)
END_METADATA

// A row of the advanced options: a title (and a line under it), then the
// control on the right.
views::View* AddOptionRow(views::View* parent,
                          int title_id,
                          int subtitle_id,
                          std::unique_ptr<views::View> control) {
  auto* row = parent->AddChildView(std::make_unique<views::BoxLayoutView>());
  row->SetBetweenChildSpacing(12);
  row->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kCenter);
  auto* texts = row->AddChildView(std::make_unique<views::BoxLayoutView>());
  texts->SetOrientation(views::BoxLayout::Orientation::kVertical);
  auto* title = texts->AddChildView(
      std::make_unique<views::Label>(l10n_util::GetStringUTF16(title_id)));
  title->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  if (subtitle_id) {
    auto* subtitle = texts->AddChildView(std::make_unique<views::Label>(
        l10n_util::GetStringUTF16(subtitle_id), views::style::CONTEXT_LABEL,
        views::style::STYLE_SECONDARY));
    subtitle->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  }
  row->SetFlexForView(texts, 1);
  views::View* added = row->AddChildView(std::move(control));
  added->GetViewAccessibility().SetName(std::u16string(title->GetText()));
  return added;
}

class ShieldPanel : public views::View, public AdblockTabHelper::Observer {
  METADATA_HEADER(ShieldPanel, views::View)

 public:
  ShieldPanel(BrowserWindowInterface* browser, AdblockTabHelper* helper)
      : browser_(browser), helper_(helper) {
    SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kVertical, gfx::Insets(), 12));

    content::WebContents* contents =
        browser->GetTabStripModel()->GetActiveWebContents();
    url_ = contents->GetLastCommittedURL();
    const bool web_page = url_.SchemeIsHTTPOrHTTPS();
    Profile* profile = browser->GetProfile();

    // The site, its state and the switch.
    auto* head = AddChildView(std::make_unique<views::BoxLayoutView>());
    head->SetBetweenChildSpacing(12);
    head->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kCenter);
    tile_ = head->AddChildView(std::make_unique<views::BoxLayoutView>());
    tile_->SetPreferredSize(gfx::Size(30, 30));
    tile_->SetMainAxisAlignment(views::BoxLayout::MainAxisAlignment::kCenter);
    tile_->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kCenter);
    gfx::Image favicon;
    if (auto* driver =
            favicon::ContentFaviconDriver::FromWebContents(contents)) {
      favicon = driver->GetFavicon();
    }
    if (web_page && !favicon.IsEmpty()) {
      auto* image = tile_->AddChildView(std::make_unique<views::ImageView>(
          ui::ImageModel::FromImage(favicon)));
      image->SetImageSize(gfx::Size(16, 16));
    } else {
      std::u16string host = base::UTF8ToUTF16(url_.host());
      if (base::StartsWith(host, u"www.")) {
        host = host.substr(4);
      }
      auto* letter = tile_->AddChildView(std::make_unique<views::Label>(
          host.empty() ? u"E" : base::i18n::ToUpper(host.substr(0, 1))));
      letter->SetTextStyle(views::style::STYLE_EMPHASIZED);
    }
    auto* names = head->AddChildView(std::make_unique<views::BoxLayoutView>());
    names->SetOrientation(views::BoxLayout::Orientation::kVertical);
    head->SetFlexForView(names, 1);
    auto* host = names->AddChildView(std::make_unique<views::Label>(
        web_page ? base::UTF8ToUTF16(url_.host())
                 : l10n_util::GetStringUTF16(IDS_ELVIND_ADBLOCK_TITLE)));
    host->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    host->SetTextStyle(views::style::STYLE_EMPHASIZED);
    host->SetElideBehavior(gfx::ELIDE_HEAD);
    state_ = names->AddChildView(std::make_unique<views::Label>(
        std::u16string(), views::style::CONTEXT_LABEL,
        views::style::STYLE_SECONDARY));
    state_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    state_->SetVisible(web_page);
    toggle_ = head->AddChildView(std::make_unique<DropToggle>(
        base::BindRepeating(&ShieldPanel::OnToggle, base::Unretained(this))));
    toggle_->SetIsOn(helper && helper->IsBlockingEnabled());
    toggle_->SetEnabled(web_page && helper);
    toggle_->GetViewAccessibility().SetName(
        l10n_util::GetStringUTF16(IDS_ELVIND_ADBLOCK_BLOCK_ON_SITE));

    // The number of blocked items.
    count_box_ = AddChildView(std::make_unique<views::BoxLayoutView>());
    count_box_->SetBetweenChildSpacing(10);
    count_box_->SetInsideBorderInsets(gfx::Insets::VH(10, 14));
    count_box_->SetCrossAxisAlignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);
    number_ = count_box_->AddChildView(std::make_unique<GradientNumber>());
    count_label_ = count_box_->AddChildView(std::make_unique<views::Label>());
    count_label_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    count_label_->SetMultiLine(true);
    count_box_->SetFlexForView(count_label_, 1);

    // The advanced options.
    advanced_button_ = AddChildView(std::make_unique<AdvancedButton>(
        base::BindRepeating(&ShieldPanel::OnAdvanced, base::Unretained(this))));
    advanced_ = AddChildView(std::make_unique<UnrollSection>());
    views::View* options = advanced_->content();

    auto level = std::make_unique<views::Combobox>(
        std::make_unique<ui::SimpleComboboxModel>(
            std::vector<ui::SimpleComboboxModel::Item>{
                ui::SimpleComboboxModel::Item(l10n_util::GetStringUTF16(
                    IDS_ELVIND_ADBLOCK_LEVEL_STANDARD)),
                ui::SimpleComboboxModel::Item(l10n_util::GetStringUTF16(
                    IDS_ELVIND_ADBLOCK_LEVEL_AGGRESSIVE))}));
    PrefService* local_state = g_browser_process->local_state();
    level->SetSelectedIndex(local_state->GetBoolean(kAggressivePref) ? 1 : 0);
    level->SetCallback(
        base::BindRepeating(&ShieldPanel::OnLevel, base::Unretained(this)));
    level_ = static_cast<views::Combobox*>(
        AddOptionRow(options, IDS_ELVIND_ADBLOCK_LEVEL,
                     IDS_ELVIND_ADBLOCK_LEVEL_SUB, std::move(level)));

    cookie_notices_ = static_cast<DropToggle*>(AddOptionRow(
        options, IDS_ELVIND_SET_HIDE_COOKIE_NOTICES,
        IDS_ELVIND_ADBLOCK_LEVEL_SUB,
        std::make_unique<DropToggle>(base::BindRepeating(
            &ShieldPanel::OnCookieNotices, base::Unretained(this)))));
    UpdateCookieNotices();

    if (web_page) {
      HostContentSettingsMap* map =
          HostContentSettingsMapFactory::GetForProfile(profile);
      auto scripts = std::make_unique<DropToggle>(
          base::BindRepeating(&ShieldPanel::OnScripts, base::Unretained(this)));
      scripts->SetIsOn(map->GetContentSetting(url_, url_,
                                              ContentSettingsType::JAVASCRIPT) ==
                       CONTENT_SETTING_BLOCK);
      scripts_ = static_cast<DropToggle*>(AddOptionRow(
          options, IDS_ELVIND_ADBLOCK_BLOCK_SCRIPTS, 0, std::move(scripts)));

      scoped_refptr<content_settings::CookieSettings> cookie_settings =
          CookieSettingsFactory::GetForProfile(profile);
      auto cookies = std::make_unique<views::Combobox>(
          std::make_unique<ui::SimpleComboboxModel>(
              std::vector<ui::SimpleComboboxModel::Item>{
                  ui::SimpleComboboxModel::Item(l10n_util::GetStringUTF16(
                      IDS_ELVIND_PERMISSION_BLOCK)),
                  ui::SimpleComboboxModel::Item(l10n_util::GetStringUTF16(
                      IDS_ELVIND_PERMISSION_ALLOW))}));
      if (cookie_settings->ShouldBlockThirdPartyCookies()) {
        cookies->SetSelectedIndex(
            cookie_settings->IsThirdPartyAccessAllowed(url_) ? 1 : 0);
      } else {
        // Allowed on all sites: Chromium cannot block them on one site only.
        cookies->SetSelectedIndex(1);
        cookies->SetEnabled(false);
        cookies->SetTooltipTextAndAccessibleName(
            l10n_util::GetStringUTF16(IDS_ELVIND_ADBLOCK_COOKIES_ALL_SITES));
      }
      cookies->SetCallback(
          base::BindRepeating(&ShieldPanel::OnCookies, base::Unretained(this)));
      cookies_ = static_cast<views::Combobox*>(AddOptionRow(
          options, IDS_ELVIND_ADBLOCK_COOKIES, 0, std::move(cookies)));
    }

    AddChildView(std::make_unique<views::Separator>());

    // Filter lists and settings, side by side and as wide as each other.
    auto* buttons = AddChildView(std::make_unique<views::View>());
    buttons->SetLayoutManager(std::make_unique<views::TableLayout>())
        ->AddColumn(views::LayoutAlignment::kStretch,
                    views::LayoutAlignment::kCenter, 1.0f,
                    views::TableLayout::ColumnSize::kUsePreferred, 0, 0)
        .AddPaddingColumn(views::TableLayout::kFixedSize, 8)
        .AddColumn(views::LayoutAlignment::kStretch,
                   views::LayoutAlignment::kCenter, 1.0f,
                   views::TableLayout::ColumnSize::kUsePreferred, 0, 0)
        .LinkColumnSizes({0, 2})
        .AddRows(1, views::TableLayout::kFixedSize);
    for (bool lists : {true, false}) {
      auto* button = buttons->AddChildView(std::make_unique<views::MdTextButton>(
          base::BindRepeating(&ShieldPanel::OnSettings, base::Unretained(this),
                              lists),
          l10n_util::GetStringUTF16(lists ? IDS_ELVIND_ADBLOCK_FILTER_LISTS
                                          : IDS_ELVIND_ADBLOCK_SETTINGS_BUTTON)));
      // Neutral outline and text, as in the preview.
      button->SetStrokeColorIdOverride(ui::kColorSeparator);
      button->SetEnabledTextColors(ui::kColorLabelForeground);
    }

    if (web_page) {
      auto* hint = AddChildView(std::make_unique<views::Label>(
          l10n_util::GetStringUTF16(IDS_ELVIND_ADBLOCK_HINT),
          views::style::CONTEXT_LABEL, views::style::STYLE_SECONDARY));
      hint->SetMultiLine(true);
      hint->SetHorizontalAlignment(gfx::ALIGN_CENTER);
    }

    if (helper_) {
      observation_.Observe(helper_.get());
    }
    UpdateState();
  }

  void OnThemeChanged() override {
    views::View::OnThemeChanged();
    const bool dark = color_utils::IsDark(
        GetColorProvider()->GetColor(ui::kColorDialogBackground));
    count_box_->SetBackground(views::CreateRoundedRectBackground(
        dark ? SkColorSetRGB(0x2A, 0x2A, 0x31) : SkColorSetRGB(0xF1, 0xEF, 0xF7),
        10));
    tile_->SetBackground(views::CreateRoundedRectBackground(
        dark ? SkColorSetRGB(0x45, 0x45, 0x4F) : SkColorSetRGB(0xE6, 0xE3, 0xEF),
        8));
  }

  // AdblockTabHelper::Observer:
  void OnAdblockStateChanged() override { UpdateState(); }

 private:
  void UpdateState() {
    const bool on = helper_ && helper_->IsBlockingEnabled();
    const int count = on ? helper_->blocked_count() : 0;
    state_->SetText(l10n_util::GetStringUTF16(
        on ? IDS_ELVIND_ADBLOCK_STATE_ON : IDS_ELVIND_ADBLOCK_STATE_OFF));
    number_->SetNumber(count);
    count_label_->SetText(
        l10n_util::GetPluralStringFUTF16(IDS_ELVIND_ADBLOCK_BLOCKED_LABEL,
                                         count));
  }

  void OnToggle() {
    if (helper_) {
      helper_->SetBlockingEnabledForSite(toggle_->is_on());
    }
    UpdateState();
  }

  void OnAdvanced() {
    const bool open = !advanced_->is_open();
    advanced_->SetOpen(open);
    advanced_button_->SetOpen(open);
  }

  void OnLevel() {
    g_browser_process->local_state()->SetBoolean(
        kAggressivePref, level_->GetSelectedIndex() == 1u);
    UpdateCookieNotices();
  }

  void OnCookieNotices() {
    g_browser_process->local_state()->SetBoolean(kHideCookieNoticesPref,
                                                 cookie_notices_->is_on());
  }

  // The Aggressive level hides cookie notices in any case.
  void UpdateCookieNotices() {
    PrefService* local_state = g_browser_process->local_state();
    const bool aggressive = local_state->GetBoolean(kAggressivePref);
    cookie_notices_->SetIsOn(aggressive ||
                             local_state->GetBoolean(kHideCookieNoticesPref));
    cookie_notices_->SetEnabled(!aggressive);
  }

  void OnScripts() {
    HostContentSettingsMapFactory::GetForProfile(browser_->GetProfile())
        ->SetContentSettingDefaultScope(
            url_, GURL(), ContentSettingsType::JAVASCRIPT,
            scripts_->is_on() ? CONTENT_SETTING_BLOCK
                              : CONTENT_SETTING_DEFAULT);
    Reload();
  }

  void OnCookies() {
    scoped_refptr<content_settings::CookieSettings> cookie_settings =
        CookieSettingsFactory::GetForProfile(browser_->GetProfile());
    if (cookies_->GetSelectedIndex() == 1u) {
      cookie_settings->SetCookieSettingForUserBypass(url_);
    } else {
      cookie_settings->ResetThirdPartyCookieSetting(url_);
    }
    Reload();
  }

  void Reload() {
    if (content::WebContents* contents =
            browser_->GetTabStripModel()->GetActiveWebContents()) {
      contents->GetController().Reload(content::ReloadType::NORMAL,
                                       /*check_for_repost=*/true);
    }
  }

  void OnSettings(bool lists) {
    chrome::ShowSettingsSubPage(browser_,
                                lists ? "privacy?elvind=lists" : "privacy");
    GetWidget()->Close();
  }

  raw_ptr<BrowserWindowInterface> browser_;
  raw_ptr<AdblockTabHelper> helper_;
  GURL url_;
  raw_ptr<views::BoxLayoutView> tile_ = nullptr;
  raw_ptr<views::Label> state_ = nullptr;
  raw_ptr<DropToggle> toggle_ = nullptr;
  raw_ptr<views::BoxLayoutView> count_box_ = nullptr;
  raw_ptr<GradientNumber> number_ = nullptr;
  raw_ptr<views::Label> count_label_ = nullptr;
  raw_ptr<AdvancedButton> advanced_button_ = nullptr;
  raw_ptr<UnrollSection> advanced_ = nullptr;
  raw_ptr<views::Combobox> level_ = nullptr;
  raw_ptr<DropToggle> cookie_notices_ = nullptr;
  raw_ptr<DropToggle> scripts_ = nullptr;
  raw_ptr<views::Combobox> cookies_ = nullptr;
  base::ScopedObservation<AdblockTabHelper, AdblockTabHelper::Observer>
      observation_{this};
};

BEGIN_METADATA(ShieldPanel)
END_METADATA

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
    gfx::RectF area(c.x() - r, c.y() - r, 2 * r, 2 * r);
    area.Outset(2);
    elvind::motion::PaintOnCpu(
        canvas, gfx::ToEnclosingRect(area),
        [&](gfx::Canvas* memory) { memory->DrawCircle(c, r, ring); });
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
  bubble->SetShowCloseButton(false);
  bubble->set_fixed_width(340);
  bubble->SetTitle(l10n_util::GetStringUTF16(IDS_ELVIND_ADBLOCK_TITLE));
  bubble->SetShowTitle(false);
  views::View* panel = bubble->SetContentsView(
      std::make_unique<ShieldPanel>(browser_.get(), GetActiveHelper()));
  bubble_delegate_ = std::move(bubble);
  bubble_widget_ = views::BubbleDialogDelegate::CreateBubble(
      bubble_delegate_.get(),
      base::BindOnce(&ShieldButton::OnBubbleClosed,
                     weak_factory_.GetWeakPtr()));
  // The panel unrolls, its rows one after another (ADR 10).
  elvind::motion::Unroll(bubble_widget_.get(), panel);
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

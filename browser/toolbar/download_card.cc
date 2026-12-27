// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/toolbar/download_card.h"

#include <algorithm>
#include <optional>
#include <string_view>
#include <utility>

#include "base/containers/fixed_flat_map.h"
#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "cc/paint/paint_flags.h"
#include "cc/paint/paint_shader.h"
#include "elvind/motion/motion.h"
#include "elvind/motion/motion_tokens.h"
#include "elvind/motion/widget_motion.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkPathBuilder.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/layer.h"
#include "ui/events/event.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/gfx/shadow_value.h"
#include "ui/gfx/skia_paint_util.h"
#include "ui/gfx/text_elider.h"
#include "ui/gfx/text_utils.h"
#include "ui/views/animation/animation_builder.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/controls/button/label_button.h"
#include "ui/views/controls/label.h"
#include "ui/views/input_event_activation_protector.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"

namespace elvind {

namespace {

using motion::kSoftTween;

// The card, as in the approved preview.
constexpr int kWidth = 236;
constexpr int kHeight = 54;
constexpr int kPadX = 12;
constexpr int kPadY = 11;
constexpr int kTile = 32;
constexpr int kGap = 10;
constexpr int kRadius = 12;
// Its top edge is this far below the center of the icon.
constexpr int kBelowIcon = 26;
// Room around it for the shadow, the arrow and the pill.
constexpr int kSide = 16;
constexpr int kTop = 14;
constexpr int kBottom = 24;

constexpr base::TimeDelta kOpenTime = base::Milliseconds(2800);

// The color of the tile, by type of file.
SkColor TypeColor(const std::string& ext) {
  constexpr SkColor kDocument = SkColorSetRGB(0xFF, 0x6B, 0x6B);
  constexpr SkColor kArchive = SkColorSetRGB(0xFF, 0xD1, 0x66);
  constexpr SkColor kVideo = SkColorSetRGB(0x4F, 0xB3, 0xFF);
  constexpr SkColor kImage = SkColorSetRGB(0x3D, 0xDC, 0x97);
  constexpr SkColor kAudio = SkColorSetRGB(0xC0, 0x84, 0xFC);
  static constexpr auto kColors =
      base::MakeFixedFlatMap<std::string_view, SkColor>({
          {"pdf", kDocument},  {"zip", kArchive}, {"7z", kArchive},
          {"rar", kArchive},   {"gz", kArchive},  {"tar", kArchive},
          {"mp4", kVideo},     {"mkv", kVideo},   {"webm", kVideo},
          {"mov", kVideo},     {"avi", kVideo},   {"jpg", kImage},
          {"jpeg", kImage},    {"png", kImage},   {"gif", kImage},
          {"webp", kImage},    {"svg", kImage},   {"mp3", kAudio},
          {"wav", kAudio},     {"flac", kAudio},  {"ogg", kAudio},
          {"m4a", kAudio},
      });
  const auto it = kColors.find(ext);
  return it == kColors.end() ? SkColorSetRGB(0x99, 0x99, 0x99) : it->second;
}

gfx::FontList Font(int size, gfx::Font::Weight weight) {
  const gfx::FontList base;
  return base.Derive(size - base.GetFontSize(), gfx::Font::NORMAL, weight);
}

std::unique_ptr<views::Label> MakeLabel(const std::u16string& text,
                                        const gfx::FontList& font,
                                        SkColor color) {
  auto label = std::make_unique<views::Label>(
      text, views::Label::CustomFont{font});
  label->SetAutoColorReadabilityEnabled(false);
  // The card has a transparent window.
  label->SetSubpixelRenderingEnabled(false);
  label->SetEnabledColor(color);
  label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  return label;
}

// The small gradient disc with a tick, on the corner of the tile.
class TickView : public views::View {
  METADATA_HEADER(TickView, views::View)

 public:
  explicit TickView(SkColor card) : card_(card) {}

  void OnPaint(gfx::Canvas* canvas) override {
    const gfx::PointF c(width() / 2.0f, height() / 2.0f);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(card_);
    canvas->DrawCircle(c, 9.5f, flags);
    const SkColor4f colors[] = {SkColor4f::FromColor(motion::kElioViolet),
                                SkColor4f::FromColor(motion::kElioPeach)};
    const SkPoint points[] = {SkPoint::Make(c.x() - 6, c.y() - 6),
                              SkPoint::Make(c.x() + 6, c.y() + 6)};
    flags.setShader(cc::PaintShader::MakeLinearGradient(
        points, colors, nullptr, 2, SkTileMode::kClamp));
    canvas->DrawCircle(c, 7.5f, flags);
    cc::PaintFlags line;
    line.setAntiAlias(true);
    line.setStyle(cc::PaintFlags::kStroke_Style);
    line.setStrokeWidth(1.7f);
    line.setStrokeCap(cc::PaintFlags::kRound_Cap);
    line.setStrokeJoin(cc::PaintFlags::kRound_Join);
    line.setColor(SK_ColorWHITE);
    SkPathBuilder tick;
    tick.moveTo(c.x() - 3.3f, c.y() + 0.2f);
    tick.lineTo(c.x() - 1.2f, c.y() + 2.3f);
    tick.lineTo(c.x() + 3.3f, c.y() - 2.5f);
    canvas->DrawPath(tick.detach(), line);
  }

 private:
  const SkColor card_;
};

BEGIN_METADATA(TickView)
END_METADATA

// "Apri".
class OpenButton : public views::LabelButton {
  METADATA_HEADER(OpenButton, views::LabelButton)

 public:
  OpenButton(PressedCallback callback, const std::u16string& text, SkColor color)
      : views::LabelButton(std::move(callback), text) {
    SetBorder(views::CreateEmptyBorder(gfx::Insets::VH(5, 9)));
    SetMinSize(gfx::Size());
    label()->SetFontList(Font(12, gfx::Font::Weight::SEMIBOLD));
    label()->SetAutoColorReadabilityEnabled(false);
    label()->SetSubpixelRenderingEnabled(false);
    SetEnabledTextColors(color);
    Fill();
  }

  void StateChanged(ButtonState old_state) override {
    views::LabelButton::StateChanged(old_state);
    Fill();
  }

 private:
  void Fill() {
    const bool hot = GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
    SetBackground(views::CreateRoundedRectBackground(
        SkColorSetA(static_cast<SkColor>(motion::kElioViolet),
                    hot ? 0x59 : 0x33),
        8));
    SchedulePaint();
  }
};

BEGIN_METADATA(OpenButton)
END_METADATA

void AddLayer(views::View* view) {
  view->SetPaintToLayer();
  view->layer()->SetFillsBoundsOpaquely(false);
}

}  // namespace

class DownloadCardView : public views::View {
  METADATA_HEADER(DownloadCardView, views::View)

 public:
  explicit DownloadCardView(
      base::RepeatingCallback<void(base::RepeatingClosure)> on_open)
      : on_open_(std::move(on_open)) {
    body_ = AddChildView(std::make_unique<views::View>());
    body_->SetBounds(kSide + kPadX, kTop + kPadY, kWidth - 2 * kPadX,
                     kHeight - kPadY);
    AddLayer(body_);
    pill_ = AddChildView(std::make_unique<views::Label>(
        std::u16string(), views::Label::CustomFont{
                              Font(10, gfx::Font::Weight::BOLD)}));
    pill_->SetAutoColorReadabilityEnabled(false);
    pill_->SetSubpixelRenderingEnabled(false);
    pill_->SetBorder(views::CreateEmptyBorder(gfx::Insets::VH(0, 8)));
    AddLayer(pill_);
    pill_->SetVisible(false);
  }

  void set_arrow_x(int x) {
    if (arrow_x_ != x) {
      arrow_x_ = x;
      SchedulePaint();
    }
  }

  // The first file: the tick arrives once the card has grown.
  void SetFile(const DownloadCardFile& file) {
    Fill(file);
    GrowTick(base::Milliseconds(230));
  }

  // Another file: the old one leaves upwards, the new one comes from below.
  void ChangeFile(const DownloadCardFile& file) {
    next_ = file;
    // No click meant for the old file opens the new one.
    protector_.MaybeUpdateViewProtectedTimeStamp(/*force=*/true);
    if (!motion::ShouldAnimate()) {
      Swap();
      return;
    }
    if (swapping_) {
      return;
    }
    swapping_ = true;
    gfx::Transform up;
    up.Translate(0, -10);
    views::AnimationBuilder()
        .OnEnded(base::BindOnce(&DownloadCardView::Swap,
                                weak_factory_.GetWeakPtr()))
        .OnAborted(base::BindOnce(&DownloadCardView::Swap,
                                  weak_factory_.GetWeakPtr()))
        .Once()
        .SetDuration(base::Milliseconds(140))
        .SetTransform(body_->layer(), up, motion::kExitTween)
        .SetOpacity(body_->layer(), 0.0f, motion::kExitTween);
  }

  void SetCount(const std::u16string& text, bool animate) {
    pill_->SetVisible(!text.empty());
    if (text.empty()) {
      return;
    }
    pill_->SetText(text);
    const bool dark = IsDark();
    pill_->SetEnabledColor(dark ? SkColorSetRGB(0xE3, 0xDB, 0xFF)
                                : SkColorSetRGB(0x4C, 0x2A, 0xA8));
    pill_->SetBackground(views::CreateRoundedRectBackground(
        dark ? SkColorSetRGB(0x3A, 0x2F, 0x5C) : SkColorSetRGB(0xE3, 0xDB, 0xFF),
        8));
    // 16 px high, so that it stays clear of the button under it.
    const int pill_width = pill_->GetPreferredSize().width();
    pill_->SetBounds(kSide + kWidth - 10 - pill_width, kTop - 10, pill_width,
                     16);
    if (animate && motion::ShouldAnimate()) {
      pill_->layer()->SetTransform(Around(pill_, 0.5f, 0));
      views::AnimationBuilder()
          .Once()
          .SetDuration(motion::kMedium)
          .SetTransform(pill_->layer(), gfx::Transform(), kSoftTween);
    }
  }

  // views::View:
  void AddedToWidget() override { protector_.VisibilityChanged(true); }
  void OnPaint(gfx::Canvas* canvas) override {
    const SkColor color = CardColor();
    const gfx::RectF card(GetMirroredRect(gfx::Rect(kSide, kTop, kWidth, kHeight)));
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(color);
    flags.setLooper(gfx::CreateShadowDrawLooper(
        {gfx::ShadowValue(gfx::Vector2d(0, 6), 18, SkColorSetA(SK_ColorBLACK, 0x58)),
         gfx::ShadowValue(gfx::Vector2d(0, 1), 3, SkColorSetA(SK_ColorBLACK, 0x40))}));
    canvas->DrawRoundRect(card, kRadius, flags);
    // The arrow: a small square on its corner, half inside the card.
    flags.setLooper(nullptr);
    const float x = GetMirroredXInView(arrow_x_);
    const float y = kTop + 1;
    constexpr float kHalf = 8.0f;
    SkPathBuilder arrow;
    arrow.moveTo(x - kHalf, y);
    arrow.lineTo(x - 1.2f, y - kHalf + 1.2f);
    arrow.quadTo(x, y - kHalf, x + 1.2f, y - kHalf + 1.2f);
    arrow.lineTo(x + kHalf, y);
    arrow.close();
    canvas->DrawPath(arrow.detach(), flags);
  }

 private:
  SkColor CardColor() const {
    return GetColorProvider()->GetColor(ui::kColorBubbleBackground);
  }
  bool IsDark() const { return color_utils::IsDark(CardColor()); }

  static gfx::Transform Around(const views::View* view,
                               float scale,
                               float degrees) {
    const float x = view->width() / 2.0f;
    const float y = view->height() / 2.0f;
    gfx::Transform t;
    t.Translate(x, y);
    t.Rotate(degrees);
    t.Scale(scale, scale);
    t.Translate(-x, -y);
    return t;
  }

  void Swap() {
    swapping_ = false;
    if (!next_) {
      return;
    }
    Fill(*next_);
    next_.reset();
    if (!motion::ShouldAnimate()) {
      return;
    }
    gfx::Transform down;
    down.Translate(0, 10);
    body_->layer()->SetTransform(down);
    body_->layer()->SetOpacity(0.0f);
    views::AnimationBuilder()
        .Once()
        .SetDuration(motion::kMedium)
        .SetTransform(body_->layer(), gfx::Transform(), kSoftTween)
        .SetOpacity(body_->layer(), 1.0f, kSoftTween);
    GrowTick(base::Milliseconds(120));
  }

  void GrowTick(base::TimeDelta delay) {
    if (!motion::ShouldAnimate()) {
      return;
    }
    tick_->layer()->SetTransform(Around(tick_, 0.01f, -45));
    views::AnimationBuilder()
        .Once()
        .Offset(delay)
        .SetDuration(motion::kMedium)
        .SetTransform(tick_->layer(), gfx::Transform(), kSoftTween);
  }

  void Fill(const DownloadCardFile& file) {
    tick_ = nullptr;
    body_->RemoveAllChildViews();
    const SkColor card = CardColor();
    const bool dark = IsDark();
    const SkColor text = GetColorProvider()->GetColor(ui::kColorLabelForeground);
    const SkColor secondary =
        GetColorProvider()->GetColor(ui::kColorLabelForegroundSecondary);

    // The name is shortened before its extension, which is always whole.
    std::u16string stem = file.name;
    std::u16string ext;
    if (const size_t dot = stem.rfind(u'.');
        dot != std::u16string::npos && dot > 0 && stem.size() - dot <= 12) {
      ext = stem.substr(dot);
      stem.resize(dot);
    }

    // The type.
    const std::string type =
        ext.size() > 1 && ext.size() <= 5 && base::IsStringASCII(ext)
            ? base::ToLowerASCII(base::UTF16ToASCII(ext.substr(1)))
            : std::string();
    const SkColor type_color = TypeColor(type);
    const SkColor tile_color =
        color_utils::AlphaBlend(type_color, card, SkAlpha{0x26});
    auto* tile = body_->AddChildView(MakeLabel(
        type.empty() ? u"FILE" : base::ToUpperASCII(base::ASCIIToUTF16(type)),
        Font(9, gfx::Font::Weight::EXTRA_BOLD),
        color_utils::BlendForMinContrast(type_color, tile_color).color));
    tile->SetHorizontalAlignment(gfx::ALIGN_CENTER);
    tile->SetBackground(views::CreateRoundedRectBackground(tile_color, 9));
    tile->SetBounds(0, 0, kTile, kTile);
    tick_ = body_->AddChildView(std::make_unique<TickView>(card));
    tick_->SetBounds(kTile + 5 - 7 - 10, kTile + 5 - 7 - 10, 20, 20);
    AddLayer(tick_);

    // "Apri", on the right.
    auto* open = body_->AddChildView(std::make_unique<OpenButton>(
        base::BindRepeating(&DownloadCardView::OnOpen, base::Unretained(this),
                            file.open),
        file.open_label,
        dark ? SkColorSetRGB(0xE3, 0xDB, 0xFF) : SkColorSetRGB(0x4C, 0x2A, 0xA8)));
    const gfx::Size open_size = open->GetPreferredSize();
    const int open_x = body_->width() - open_size.width();
    open->SetBounds(open_x, (kTile - open_size.height()) / 2,
                    open_size.width(), open_size.height());

    // Name and size, in between.
    const int x = kTile + kGap;
    const int available = open_x - kGap - x;
    const gfx::FontList name_font = Font(13, gfx::Font::Weight::SEMIBOLD);
    const int ext_width =
        std::min(available, gfx::GetStringWidth(ext, name_font));
    auto* name = body_->AddChildView(MakeLabel(
        gfx::ElideText(stem, name_font, available - ext_width, gfx::ELIDE_TAIL),
        name_font, text));
    auto* name_ext = body_->AddChildView(MakeLabel(ext, name_font, text));
    auto* details = body_->AddChildView(MakeLabel(
        file.details, Font(11, gfx::Font::Weight::NORMAL), secondary));
    details->SetElideBehavior(gfx::ELIDE_TAIL);
    const int name_width =
        std::min(available - ext_width, name->GetPreferredSize().width());
    const int name_height = name->GetPreferredSize().height();
    const int details_height = details->GetPreferredSize().height();
    const int y = (kTile - name_height - details_height) / 2;
    name->SetBounds(x, y, name_width, name_height);
    name_ext->SetBounds(x + name_width, y, ext_width, name_height);
    details->SetBounds(x, y + name_height, available, details_height);
    body_->SchedulePaint();
  }

  void OnOpen(base::RepeatingClosure open, const ui::Event& event) {
    // The card appears by itself: a click that was already on its way (a page
    // can ask for a double click) must not open the file.
    if (swapping_ || protector_.IsPossiblyUnintendedInteraction(
                         event, /*allow_key_events=*/false)) {
      return;
    }
    on_open_.Run(std::move(open));
  }

  const base::RepeatingCallback<void(base::RepeatingClosure)> on_open_;
  raw_ptr<views::View> body_ = nullptr;
  raw_ptr<views::Label> pill_ = nullptr;
  raw_ptr<views::View> tick_ = nullptr;
  int arrow_x_ = 0;
  bool swapping_ = false;
  std::optional<DownloadCardFile> next_;
  views::InputEventActivationProtector protector_;
  base::WeakPtrFactory<DownloadCardView> weak_factory_{this};
};

BEGIN_METADATA(DownloadCardView)
END_METADATA

DownloadCard::DownloadCard(views::View* icon) : icon_(icon) {}

DownloadCard::~DownloadCard() {
  observations_.RemoveAllObservations();
  view_ = nullptr;
  window_ = nullptr;
}

bool DownloadCard::IsOpen() const {
  return view_ != nullptr;
}

void DownloadCard::Show(const DownloadCardFile& file,
                        const std::u16string& count) {
  if (IsOpen()) {
    view_->ChangeFile(file);
    view_->SetCount(count, /*animate=*/true);
    timer_.Start(FROM_HERE, kOpenTime, this, &DownloadCard::OnTimer);
    return;
  }
  views::View* icon = icon_.view();
  if (!icon || !icon->GetWidget() || !icon->IsDrawn()) {
    return;
  }
  window_ = icon->GetWidget()->GetTopLevelWidget();
  widget_ = std::make_unique<views::Widget>();
  views::Widget::InitParams params(
      views::Widget::InitParams::CLIENT_OWNS_WIDGET,
      views::Widget::InitParams::TYPE_POPUP);
  params.parent = window_->GetNativeView();
  params.activatable = views::Widget::InitParams::Activatable::kNo;
  params.opacity = views::Widget::InitParams::WindowOpacity::kTranslucent;
  params.shadow_type = views::Widget::InitParams::ShadowType::kNone;
  params.name = "ElvindDownloadCard";
  widget_->Init(std::move(params));
  view_ = widget_->SetContentsView(std::make_unique<DownloadCardView>(
      base::BindRepeating(&DownloadCard::OnOpenPressed,
                          base::Unretained(this))));
  observations_.AddObservation(window_);
  observations_.AddObservation(widget_.get());
  Place();
  view_->SetFile(file);
  view_->SetCount(count, /*animate=*/false);
  motion::GrowFrom(widget_.get(), icon->GetBoundsInScreen().CenterPoint());
  widget_->ShowInactive();
  timer_.Start(FROM_HERE, kOpenTime, this, &DownloadCard::OnTimer);
  follow_.Start(FROM_HERE, base::Milliseconds(50), this, &DownloadCard::Place);
}

void DownloadCard::Close(bool into_icon) {
  if (!IsOpen()) {
    return;
  }
  timer_.Stop();
  follow_.Stop();
  view_ = nullptr;
  window_ = nullptr;
  observations_.RemoveAllObservations();
  if (views::View* icon = icon_.view();
      into_icon && icon && icon->GetWidget() && icon->IsDrawn()) {
    motion::ShrinkInto(widget_.get(), icon->GetBoundsInScreen().CenterPoint());
  }
  widget_->Close();
}

void DownloadCard::OnWidgetBoundsChanged(views::Widget* widget,
                                         const gfx::Rect& new_bounds) {
  if (widget == window_) {
    Place();
  }
}

void DownloadCard::OnWidgetDestroying(views::Widget* widget) {
  timer_.Stop();
  follow_.Stop();
  view_ = nullptr;
  window_ = nullptr;
  observations_.RemoveAllObservations();
}

void DownloadCard::Place() {
  views::View* icon = icon_.view();
  if (!icon || !icon->GetWidget() || !window_ || !view_) {
    return;
  }
  const gfx::Point center = icon->GetBoundsInScreen().CenterPoint();
  const gfx::Rect window = window_->GetClientAreaBoundsInScreen();
  const int x = std::max(
      window.x() + 8,
      std::min(center.x() - kWidth / 2, window.right() - 8 - kWidth));
  const gfx::Rect bounds(x - kSide, center.y() + kBelowIcon - kTop,
                         kWidth + 2 * kSide, kTop + kHeight + kBottom);
  if (widget_->GetWindowBoundsInScreen() != bounds) {
    widget_->SetBounds(bounds);
  }
  view_->set_arrow_x(center.x() - x + kSide);
}

void DownloadCard::OnTimer() {
  // It stays while the pointer is on it.
  if (view_ && view_->IsMouseHovered()) {
    timer_.Start(FROM_HERE, base::Seconds(1), this, &DownloadCard::OnTimer);
    return;
  }
  Close(/*into_icon=*/true);
}

void DownloadCard::OnOpenPressed(base::RepeatingClosure open) {
  Close(/*into_icon=*/true);
  open.Run();
}

}  // namespace elvind

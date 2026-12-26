// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The installer's window (ADR 17), drawn with Direct2D in a layered window:
// its shadow, its height that changes and its blur are ours, so it looks the
// same on Windows 10 and 11. Only Windows' own libraries, no Chromium code.

#ifdef UNSAFE_BUFFERS_BUILD
// The window is drawn in a bitmap owned by GDI.
#pragma allow_unsafe_buffers
#endif

#include "elvind/installer_window/installer_window.h"

#include <d2d1.h>
#include <d2d1helper.h>
#include <dwmapi.h>
#include <dwrite.h>
#include <shobjidl.h>
#include <windowsx.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "elvind/installer_window/installer_strings.h"

namespace elvind::installer_window {

namespace {

using Microsoft::WRL::ComPtr;

// Everything is in the design's units (1/96 inch) and scaled for the screen.
constexpr float kWidth = 520;
constexpr float kMargin = 44;  // Room for the shadow around the card.
constexpr float kMaxHeight = 640;
constexpr float kPadding = 28;
constexpr float kRadius = 12;
constexpr float kLogoHeight = 121;
constexpr float kLogoScale = kWidth / 480;

// Durations in milliseconds, those of the approved preview.
constexpr double kEnterTime = 420;
constexpr double kLeaveTime = 260;
constexpr double kUnrollTime = 320;
constexpr double kStretchTime = 600;
constexpr double kShrinkTime = 620;

struct Color {
  float r, g, b, a = 1;
};

constexpr Color Rgb(uint32_t rgb, float a = 1) {
  return {((rgb >> 16) & 255) / 255.f, ((rgb >> 8) & 255) / 255.f,
          (rgb & 255) / 255.f, a};
}

constexpr float Lerp(float a, float b, float t) {
  return a + (b - a) * t;
}

constexpr Color Mix(Color a, Color b, float t) {
  return {Lerp(a.r, b.r, t), Lerp(a.g, b.g, t), Lerp(a.b, b.b, t),
          Lerp(a.a, b.a, t)};
}

struct Theme {
  Color card, text, soft, line, accent, gust, helium, error;
};

constexpr Theme kLight = {Rgb(0xFFFFFF), Rgb(0x1B2230), Rgb(0x5A6274),
                          Rgb(0xDCDFE8), Rgb(0x7C4DFF), Rgb(0x5FA4E6),
                          Rgb(0x7C4DFF), Rgb(0xB3261E)};
constexpr Theme kDark = {Rgb(0x121B2C), Rgb(0xEEF2FA), Rgb(0xA3B0C7),
                         Rgb(0x2A3752), Rgb(0xB49BFF), Rgb(0xB4D8FF),
                         Rgb(0xB49BFF), Rgb(0xFFB4A8)};

// Where the bar stands when a stage of setup.exe begins, and about how long
// the stage takes: Chromium only says when stages begin, so inside one the bar
// moves towards the next, slower and slower, without ever reaching it.
// The order is that of installer::InstallerStage.
struct Stage {
  float start;
  double time;  // Milliseconds.
};
constexpr std::array<Stage, 13> kStages = {{
    {.00f, 400},   // NO_STAGE: the installer unpacks setup.exe.
    {.04f, 100},   // PRECONDITIONS
    {.05f, 3500},  // UNCOMPRESSING
    {.52f, 800},   // UNPACKING
    {.63f, 100},   // BUILDING
    {.64f, 2200},  // EXECUTING
    {.93f, 100},   // COPYING_PREFERENCES_FILE
    {.935f, 150},  // CREATING_SHORTCUTS
    {.95f, 100},   // REGISTERING_CHROME
    {.955f, 100},  // REMOVING_OLD_VERSIONS
    {.955f, 300},  // ROLLINGBACK
    {.96f, 600},   // FINISHING
    {1.f, 1},
}};

double Now() {
  static const double frequency = [] {
    LARGE_INTEGER value;
    ::QueryPerformanceFrequency(&value);
    return value.QuadPart / 1000.0;
  }();
  LARGE_INTEGER value;
  ::QueryPerformanceCounter(&value);
  return value.QuadPart / frequency;
}

// The preview's cubic-bezier(.3,0,.1,1).
float Ease(float x) {
  float low = 0, high = 1, t = x;
  for (int i = 0; i < 18; ++i) {
    t = (low + high) / 2;
    const float u = 1 - t;
    const float at = 3 * u * u * t * .3f + 3 * u * t * t * .1f + t * t * t;
    (at < x ? low : high) = t;
  }
  return 3 * (1 - t) * t * t + t * t * t;
}

float EaseInOut(float t) {
  return t < .5f ? 4 * t * t * t : 1 - std::pow(2 - 2 * t, 3.f) / 2;
}

// A value on its way from one number to another.
class Motion {
 public:
  void Set(float value) { from_ = to_ = value, time_ = 0; }
  void Go(float to, double time) {
    if (to == to_) {
      return;
    }
    from_ = Get();
    to_ = to;
    start_ = Now();
    time_ = time;
  }
  bool moving() const { return time_ > 0 && Now() < start_ + time_; }
  float linear() const {
    return time_ <= 0 ? 1.f
                      : static_cast<float>(
                            std::clamp((Now() - start_) / time_, 0.0, 1.0));
  }
  float Get() const { return Lerp(from_, to_, Ease(linear())); }
  float to() const { return to_; }

 private:
  float from_ = 0;
  float to_ = 0;
  double start_ = 0;
  double time_ = 0;
};

bool ReadLightTheme() {
  DWORD light = 1;
  DWORD size = sizeof(light);
  ::RegGetValueW(
      HKEY_CURRENT_USER,
      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
      L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
  return light != 0;
}

// Things that can be clicked, in the order of the Tab key.
enum Item {
  kNone,
  kJustMe,
  kAllUsers,
  kFolder,
  kDesktop,
  kStartMenu,
  kTaskbar,
  kOpenWhenDone,
  kStartWithWindows,
  kUpdateAutomatically,
  kLanguage,
  kMain,       // Install, Update, Open, Try again.
  kSecondary,  // Options, Close.
  kCloseBox,
  kItemCount,
};

enum class Page { kStart, kWorking, kDone, kReady, kFailed };

class Window {
 public:
  Window(HINSTANCE instance, const Setup& setup, Delegate* delegate)
      : instance_(instance),
        setup_(setup),
        choices_(setup.choices),
        delegate_(delegate) {}

  int Run();

 private:
  static LRESULT CALLBACK Procedure(HWND, UINT, WPARAM, LPARAM);
  LRESULT Handle(UINT message, WPARAM wparam, LPARAM lparam);

  bool Create();
  bool CreateGraphics();
  bool CreateBitmap();
  void SetDpi(UINT dpi);
  void Loop();
  bool Animating() const;
  void Step();

  // Drawing.
  void Render();
  void Draw();
  void DrawLogo(float top);
  float DrawPanel(float top);
  void DrawButton(Item item, D2D1_RECT_F rect, const wchar_t* text);
  void DrawTile(Item item, D2D1_RECT_F rect, const wchar_t* text, bool on);
  void DrawSwitch(Item item, float y, const wchar_t* text, bool on);
  void DrawFocus(Item item, D2D1_RECT_F rect, float radius);
  void Text(const std::wstring& text,
            D2D1_RECT_F rect,
            float size,
            Color color,
            bool centered,
            bool bold = false,
            bool wrap = false);
  float TextHeight(const std::wstring& text, float width, float size);
  ComPtr<IDWriteTextLayout> Layout(const std::wstring& text,
                                   float width,
                                   float size,
                                   bool bold,
                                   bool wrap);
  void Fill(D2D1_RECT_F rect, float radius, Color color);
  void Outline(D2D1_RECT_F rect, float radius, Color color, float width = 1);
  void Line(float x1, float y1, float x2, float y2, Color color, float width);
  ID2D1Brush* Brush(Color color);
  void AddItem(Item item, D2D1_RECT_F rect);
  void Blur(int radius);

  // What the clicks do.
  Item HitTest(LPARAM lparam) const;
  void Press(Item item);
  void SetHover(Item item);
  void MoveFocus(int direction);
  bool Enabled(Item item) const;
  void OpenOptions(bool open);
  void PickFolder();
  void PickLanguage();
  void Install();
  void Finish();
  void Leave(int exit_code);
  void Announce();

  const Strings& strings() const { return kStrings[language_index()]; }
  size_t language_index() const {
    return choices_.language >= 0 ? static_cast<size_t>(choices_.language)
                                  : FindLanguage(setup_.windows_locale);
  }
  std::wstring FolderText() const {
    if (choices_.all_users) {
      return setup_.all_users_folder;
    }
    return choices_.folder.empty() ? setup_.user_folder : choices_.folder;
  }

  const HINSTANCE instance_;
  const Setup setup_;
  Choices choices_;
  Delegate* const delegate_;

  HWND window_ = nullptr;
  float scale_ = 1;
  bool still_ = false;  // Animations are off in Windows.
  Theme theme_ = kLight;
  bool light_ = true;

  ComPtr<ID2D1Factory> factory_;
  ComPtr<ID2D1DCRenderTarget> target_;
  ComPtr<ID2D1SolidColorBrush> brush_;
  ComPtr<ID2D1StrokeStyle> round_;
  ComPtr<IDWriteFactory> write_;
  const wchar_t* font_ = L"Segoe UI";
  HDC dc_ = nullptr;
  HBITMAP bitmap_ = nullptr;
  HGDIOBJ old_bitmap_ = nullptr;
  uint32_t* pixels_ = nullptr;
  SIZE size_ = {};
  std::vector<uint8_t> blur_copy_;
  std::vector<uint32_t> blur_sums_;

  Page page_ = Page::kStart;
  Result failure_ = Result::kFailed;
  DWORD exit_code_ = 0;
  bool bad_folder_ = false;
  bool installed_ = false;
  int result_code_ = ERROR_CANCELLED;

  Motion enter_;
  Motion leave_;
  Motion open_;     // Options unrolled.
  Motion stretch_;  // The logo turned into the progress bar.
  Motion page_change_;
  Motion scope_;
  Motion foot_;
  std::array<Motion, kItemCount> on_;
  float opacity_ = 1;

  HANDLE process_ = nullptr;
  size_t stage_ = 0;
  double stage_start_ = 0;
  float progress_ = 0;
  double last_step_ = 0;
  double work_start_ = 0;
  double done_at_ = 0;

  struct Area {
    Item item;
    D2D1_RECT_F rect;
  };
  std::vector<Area> areas_;
  D2D1_RECT_F card_ = {};
  Item hover_ = kNone;
  Item pressed_ = kNone;
  Item focus_ = kMain;
  bool show_focus_ = false;
  bool tracking_ = false;
  bool dirty_ = true;
  bool closed_ = false;
};

int Window::Run() {
  if (!CreateGraphics() || !Create()) {
    return ERROR_NOT_SUPPORTED;
  }
  Loop();
  if (dc_) {
    ::SelectObject(dc_, old_bitmap_);
    ::DeleteObject(bitmap_);
    ::DeleteDC(dc_);
  }
  return result_code_;
}

bool Window::CreateGraphics() {
  if (FAILED(::D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                                 __uuidof(ID2D1Factory), nullptr,
                                 reinterpret_cast<void**>(
                                     factory_.GetAddressOf()))) ||
      FAILED(::DWriteCreateFactory(
          DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
          reinterpret_cast<IUnknown**>(write_.GetAddressOf())))) {
    return false;
  }
  // Windows 11's font, when there is one.
  ComPtr<IDWriteFontCollection> fonts;
  UINT32 index = 0;
  BOOL found = FALSE;
  if (SUCCEEDED(write_->GetSystemFontCollection(&fonts, FALSE)) &&
      SUCCEEDED(fonts->FindFamilyName(L"Segoe UI Variable Text", &index,
                                      &found)) &&
      found) {
    font_ = L"Segoe UI Variable Text";
  }
  D2D1_STROKE_STYLE_PROPERTIES round = {};
  round.startCap = round.endCap = round.dashCap = D2D1_CAP_STYLE_ROUND;
  round.lineJoin = D2D1_LINE_JOIN_ROUND;
  round.miterLimit = 10;
  if (FAILED(factory_->CreateStrokeStyle(&round, nullptr, 0, &round_))) {
    return false;
  }
  // Software: the pixels go to a layered window, so they are needed in memory.
  const D2D1_RENDER_TARGET_PROPERTIES properties = {
      D2D1_RENDER_TARGET_TYPE_SOFTWARE,
      {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED},
      96,
      96,
      D2D1_RENDER_TARGET_USAGE_NONE,
      D2D1_FEATURE_LEVEL_DEFAULT};
  if (FAILED(factory_->CreateDCRenderTarget(&properties, &target_))) {
    return false;
  }
  const D2D1_COLOR_F black = {0, 0, 0, 1};
  target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
  return SUCCEEDED(target_->CreateSolidColorBrush(&black, nullptr, &brush_));
}

bool Window::Create() {
  WNDCLASSEXW window_class = {};
  window_class.cbSize = sizeof(window_class);
  window_class.lpfnWndProc = &Window::Procedure;
  window_class.hInstance = instance_;
  window_class.lpszClassName = L"ElvindInstallerWindow";
  // The first icon of the program, which is Elvind's.
  ::EnumResourceNamesW(
      instance_, RT_GROUP_ICON,
      [](HMODULE module, LPCWSTR, LPWSTR name, LONG_PTR result) -> BOOL {
        *reinterpret_cast<HICON*>(result) = ::LoadIconW(module, name);
        return FALSE;
      },
      reinterpret_cast<LONG_PTR>(&window_class.hIcon));
  ::RegisterClassExW(&window_class);

  // On the screen where the person is, the one with the pointer.
  POINT cursor = {};
  ::GetCursorPos(&cursor);
  MONITORINFO monitor = {};
  monitor.cbSize = sizeof(monitor);
  ::GetMonitorInfoW(::MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY),
                    &monitor);
  window_ = ::CreateWindowExW(
      WS_EX_LAYERED | WS_EX_APPWINDOW, window_class.lpszClassName, L"Elvind",
      WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX, monitor.rcWork.left,
      monitor.rcWork.top, 10, 10, nullptr, nullptr, instance_, this);
  if (!window_) {
    return false;
  }
  SetDpi(::GetDpiForWindow(window_));
  if (!bitmap_) {
    return false;
  }
  ::SetWindowPos(
      window_, nullptr,
      (monitor.rcWork.left + monitor.rcWork.right - size_.cx) / 2,
      (monitor.rcWork.top + monitor.rcWork.bottom - size_.cy) / 2, 0, 0,
      SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);

  BOOL animations = TRUE;
  ::SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0);
  still_ = !animations;
  light_ = ReadLightTheme();
  theme_ = light_ ? kLight : kDark;
  on_[kDesktop].Set(choices_.desktop);
  on_[kStartMenu].Set(choices_.start_menu);
  on_[kTaskbar].Set(choices_.taskbar);
  on_[kOpenWhenDone].Set(choices_.open_when_done);
  on_[kStartWithWindows].Set(choices_.start_with_windows);
  on_[kUpdateAutomatically].Set(choices_.update_automatically);
  scope_.Set(choices_.all_users);
  page_change_.Set(1);
  enter_.Set(still_ ? 1 : 0);
  Announce();
  Render();
  ::ShowWindow(window_, SW_SHOWNORMAL);
  ::SetForegroundWindow(window_);
  enter_.Go(1, kEnterTime);
  return true;
}

void Window::SetDpi(UINT dpi) {
  scale_ = dpi ? dpi / 96.f : 1.f;
  // On a small screen with large text the window would not fit: it shrinks.
  MONITORINFO monitor = {};
  monitor.cbSize = sizeof(monitor);
  if (::GetMonitorInfoW(::MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST),
                        &monitor)) {
    const float height =
        static_cast<float>(monitor.rcWork.bottom - monitor.rcWork.top);
    scale_ = std::min(scale_, height / kMaxHeight);
  }
  CreateBitmap();
}

bool Window::CreateBitmap() {
  const SIZE size = {
      static_cast<LONG>(std::ceil((kWidth + 2 * kMargin) * scale_)),
      static_cast<LONG>(std::ceil((kMaxHeight + 2 * kMargin) * scale_))};
  BITMAPINFO info = {};
  info.bmiHeader.biSize = sizeof(info.bmiHeader);
  info.bmiHeader.biWidth = size.cx;
  info.bmiHeader.biHeight = -size.cy;  // From the top.
  info.bmiHeader.biPlanes = 1;
  info.bmiHeader.biBitCount = 32;
  info.bmiHeader.biCompression = BI_RGB;
  void* pixels = nullptr;
  HBITMAP bitmap = ::CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &pixels,
                                      nullptr, 0);
  if (!bitmap) {
    return false;
  }
  if (!dc_) {
    dc_ = ::CreateCompatibleDC(nullptr);
    old_bitmap_ = ::SelectObject(dc_, bitmap);
  } else {
    ::SelectObject(dc_, bitmap);
    ::DeleteObject(bitmap_);
  }
  bitmap_ = bitmap;
  pixels_ = static_cast<uint32_t*>(pixels);
  size_ = size;
  dirty_ = true;
  return true;
}

// Waits for a message, for the installation, or for the next frame.
void Window::Loop() {
  while (!closed_) {
    const bool animating = Animating();
    if (!animating && !dirty_) {
      const DWORD count = process_ ? 1 : 0;
      ::MsgWaitForMultipleObjectsEx(count, count ? &process_ : nullptr,
                                    INFINITE, QS_ALLINPUT,
                                    MWMO_INPUTAVAILABLE);
    }
    MSG message;
    while (!closed_ && ::PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
      ::TranslateMessage(&message);
      ::DispatchMessageW(&message);
    }
    if (closed_) {
      return;
    }
    Step();
    if (!closed_ && (dirty_ || animating)) {
      dirty_ = false;
      Render();
      if (FAILED(::DwmFlush())) {  // The next frame of the screen.
        ::Sleep(15);
      }
    }
  }
}

bool Window::Animating() const {
  if (page_ == Page::kWorking || page_ == Page::kDone) {
    return true;
  }
  return enter_.moving() || leave_.to() > 0 || open_.moving() ||
         stretch_.moving() || page_change_.moving() || scope_.moving() ||
         foot_.moving() ||
         std::any_of(on_.begin(), on_.end(),
                     [](const Motion& motion) { return motion.moving(); });
}

// Moves the installation forward.
void Window::Step() {
  const double now = Now();
  const double passed = std::min(now - last_step_, 100.0);
  last_step_ = now;

  if (process_ && ::WaitForSingleObject(process_, 0) == WAIT_OBJECT_0) {
    DWORD exit_code = 0;
    ::GetExitCodeProcess(process_, &exit_code);
    ::CloseHandle(process_);
    process_ = nullptr;
    exit_code_ = exit_code;
    failure_ = delegate_->GetResult(exit_code);
    if (failure_ == Result::kSuccess) {
      installed_ = true;
      result_code_ = 0;
      stage_ = kStages.size() - 1;
      stage_start_ = now;
    } else {
      result_code_ = exit_code ? static_cast<int>(exit_code) : -1;
      page_ = Page::kFailed;
      focus_ = kMain;
      stretch_.Go(0, still_ ? 0 : kShrinkTime);
      page_change_.Set(0);
      page_change_.Go(1, kUnrollTime);
      Announce();
    }
  }

  if (page_ == Page::kWorking) {
    const Stage& stage = kStages[stage_];
    float target = stage.start;
    if (stage_ + 1 < kStages.size()) {
      const float inside = static_cast<float>(
          1 - std::exp(-(now - stage_start_) / stage.time));
      target = Lerp(stage.start, kStages[stage_ + 1].start, inside * .97f);
    }
    // Follows the target closely, without jumps when a stage ends early.
    progress_ = std::max(
        progress_, Lerp(progress_, target,
                        static_cast<float>(1 - std::exp(-passed / 90))));
    if (installed_ && progress_ > .995f) {
      progress_ = 1;
      Finish();
    }
  } else if (page_ == Page::kDone && now >= done_at_) {
    if (choices_.open_when_done) {
      Leave(0);
    } else {
      page_ = Page::kReady;
      focus_ = kMain;
      page_change_.Set(0);
      page_change_.Go(1, still_ ? 0 : kUnrollTime);
      Announce();
      dirty_ = true;
    }
  }
  if (leave_.to() > 0 && !leave_.moving()) {
    closed_ = true;
    ::DestroyWindow(window_);
  }
}

// Progress is at the end: the lines go back to being the logo, while the
// browser starts.
void Window::Finish() {
  page_ = Page::kDone;
  stretch_.Go(0, still_ ? 0 : kShrinkTime);
  done_at_ = Now() + (still_ ? 600 : kShrinkTime + 380);
  if (choices_.open_when_done) {
    delegate_->OpenElvind();
  } else if (choices_.start_with_windows) {
    delegate_->StartElvindInBackground();
  }
  Announce();
}

void Window::Leave(int exit_code) {
  result_code_ = exit_code;
  leave_.Go(1, still_ ? 1 : kLeaveTime);
}

// The window's title is what a screen reader says.
void Window::Announce() {
  std::wstring title = L"Elvind";
  switch (page_) {
    case Page::kStart:
      break;
    case Page::kWorking:
      title = setup_.update ? strings().updating : strings().installing;
      break;
    case Page::kDone:
      title = strings().done;
      break;
    case Page::kReady:
      title = strings().ready;
      break;
    case Page::kFailed:
      title = strings().failed;
      break;
  }
  ::SetWindowTextW(window_, title.c_str());
}

// ---------------------------------------------------------------- drawing --

ID2D1Brush* Window::Brush(Color color) {
  color.a *= opacity_;
  brush_->SetColor({color.r, color.g, color.b, color.a});
  return brush_.Get();
}

void Window::Fill(D2D1_RECT_F rect, float radius, Color color) {
  const D2D1_ROUNDED_RECT rounded = {rect, radius, radius};
  target_->FillRoundedRectangle(&rounded, Brush(color));
}

void Window::Outline(D2D1_RECT_F rect, float radius, Color color, float width) {
  const float half = width / 2;
  const D2D1_ROUNDED_RECT rounded = {
      {rect.left + half, rect.top + half, rect.right - half,
       rect.bottom - half},
      radius - half,
      radius - half};
  target_->DrawRoundedRectangle(&rounded, Brush(color), width, nullptr);
}

void Window::Line(float x1,
                  float y1,
                  float x2,
                  float y2,
                  Color color,
                  float width) {
  target_->DrawLine({x1, y1}, {x2, y2}, Brush(color), width, round_.Get());
}

ComPtr<IDWriteTextLayout> Window::Layout(const std::wstring& text,
                                         float width,
                                         float size,
                                         bool bold,
                                         bool wrap) {
  ComPtr<IDWriteTextFormat> format;
  ComPtr<IDWriteTextLayout> layout;
  if (FAILED(write_->CreateTextFormat(
          font_, nullptr,
          bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
          DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"",
          &format)) ||
      FAILED(write_->CreateTextLayout(text.c_str(),
                                      static_cast<UINT32>(text.size()),
                                      format.Get(), width, 1000, &layout))) {
    return nullptr;
  }
  if (!wrap) {
    layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    ComPtr<IDWriteInlineObject> ellipsis;
    if (SUCCEEDED(
            write_->CreateEllipsisTrimmingSign(format.Get(), &ellipsis))) {
      const DWRITE_TRIMMING trimming = {DWRITE_TRIMMING_GRANULARITY_CHARACTER,
                                        0, 0};
      layout->SetTrimming(&trimming, ellipsis.Get());
    }
  }
  return layout;
}

float Window::TextHeight(const std::wstring& text, float width, float size) {
  ComPtr<IDWriteTextLayout> layout = Layout(text, width, size, false, true);
  DWRITE_TEXT_METRICS metrics = {};
  if (layout) {
    layout->GetMetrics(&metrics);
  }
  return std::ceil(metrics.height);
}

// Draws `text` in `rect`, centered from top to bottom unless it wraps.
void Window::Text(const std::wstring& text,
                  D2D1_RECT_F rect,
                  float size,
                  Color color,
                  bool centered,
                  bool bold,
                  bool wrap) {
  ComPtr<IDWriteTextLayout> layout =
      Layout(text, rect.right - rect.left, size, bold, wrap);
  if (!layout) {
    return;
  }
  if (centered) {
    layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
  }
  float y = rect.top;
  if (!wrap) {
    DWRITE_TEXT_METRICS metrics = {};
    layout->GetMetrics(&metrics);
    y = (rect.top + rect.bottom - metrics.height) / 2;
  }
  target_->DrawTextLayout({rect.left, y}, layout.Get(), Brush(color),
                          D2D1_DRAW_TEXT_OPTIONS_NONE);
}

void Window::AddItem(Item item, D2D1_RECT_F rect) {
  areas_.push_back({item, rect});
}

void Window::DrawFocus(Item item, D2D1_RECT_F rect, float radius) {
  if (show_focus_ && focus_ == item) {
    Outline({rect.left - 3, rect.top - 3, rect.right + 3, rect.bottom + 3},
            radius + 3, theme_.accent, 2);
  }
}

void Window::DrawButton(Item item, D2D1_RECT_F rect, const wchar_t* text) {
  const float lift = hover_ == item ? .06f : 0;
  const Color violet = Mix(Rgb(0x7C4DFF), Rgb(0xFFFFFF), lift);
  const Color peach = Mix(Rgb(0xFF8A5C), Rgb(0xFFFFFF), lift);
  const std::array<D2D1_GRADIENT_STOP, 2> stops = {{
      {0, {violet.r, violet.g, violet.b, opacity_}},
      {1, {peach.r, peach.g, peach.b, opacity_}},
  }};
  ComPtr<ID2D1GradientStopCollection> collection;
  ComPtr<ID2D1LinearGradientBrush> gradient;
  const float middle = (rect.top + rect.bottom) / 2;
  const D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES line = {
      {rect.left, middle - 12}, {rect.right, middle + 12}};
  if (SUCCEEDED(target_->CreateGradientStopCollection(
          stops.data(), static_cast<UINT32>(stops.size()), D2D1_GAMMA_2_2,
          D2D1_EXTEND_MODE_CLAMP, &collection)) &&
      SUCCEEDED(target_->CreateLinearGradientBrush(
          &line, nullptr, collection.Get(), &gradient))) {
    const D2D1_ROUNDED_RECT rounded = {rect, 10, 10};
    target_->FillRoundedRectangle(&rounded, gradient.Get());
  }
  Text(text, rect, 16, Rgb(0xFFFFFF), true, true);
  DrawFocus(item, rect, 10);
  AddItem(item, rect);
}

void Window::DrawTile(Item item,
                      D2D1_RECT_F rect,
                      const wchar_t* text,
                      bool on) {
  const float old_opacity = opacity_;
  if (!Enabled(item)) {
    opacity_ *= .45f;
  }
  const float t = on_[item].Get();
  Fill(rect, 9, Mix(theme_.card, theme_.accent, .14f * t));
  const Color idle = hover_ == item && Enabled(item) ? theme_.soft : theme_.line;
  Outline(rect, 9, Mix(idle, theme_.accent, t));
  const Color ink = Mix(theme_.soft, theme_.accent, t);
  const float x = (rect.left + rect.right) / 2 - 12;
  const float y = rect.top + 10;
  constexpr float kPen = 1.6f;
  switch (item) {
    case kDesktop:
      Outline({x + 2.2f, y + 3.2f, x + 21.8f, y + 16.8f}, 2.8f, ink, kPen);
      Line(x + 12, y + 16.5f, x + 12, y + 20, ink, kPen);
      Line(x + 9, y + 20, x + 15, y + 20, ink, kPen);
      break;
    case kStartMenu:
      for (float dx : {3.2f, 12.2f}) {
        for (float dy : {3.2f, 12.2f}) {
          Outline({x + dx, y + dy, x + dx + 8.6f, y + dy + 8.6f}, 1.6f, ink,
                  kPen);
        }
      }
      break;
    default:
      Outline({x + 2.2f, y + 3.2f, x + 21.8f, y + 20.8f}, 2.8f, ink, kPen);
      Line(x + 3, y + 15, x + 21, y + 15, ink, kPen);
      Line(x + 8, y + 17.9f, x + 8.01f, y + 17.9f, ink, kPen);
      Line(x + 12, y + 17.9f, x + 12.01f, y + 17.9f, ink, kPen);
      break;
  }
  if (t > .01f) {  // The tick grows from its corner.
    const float cx = rect.right - 14;
    const float cy = rect.top + 12;
    Line(cx - 4.5f * t, cy, cx - 1.5f * t, cy + 3 * t, theme_.accent, 2);
    Line(cx - 1.5f * t, cy + 3 * t, cx + 4.5f * t, cy - 3 * t, theme_.accent,
         2);
  }
  Text(text, {rect.left + 4, rect.top + 38, rect.right - 4, rect.bottom - 6},
       13, theme_.text, true);
  opacity_ = old_opacity;
  if (Enabled(item)) {
    DrawFocus(item, rect, 9);
    AddItem(item, rect);
  }
}

void Window::DrawSwitch(Item item, float y, const wchar_t* text, bool on) {
  const float left = card_.left + kPadding;
  const float right = card_.right - kPadding;
  const float t = on_[item].Get();
  Text(text, {left, y, right - 52, y + 22}, 14, theme_.text, false);
  const D2D1_RECT_F track = {right - 40, y, right, y + 22};
  Fill(track, 11, Mix(Mix(theme_.card, theme_.soft, .55f), theme_.accent, t));
  const D2D1_ELLIPSE knob = {{right - 29 + 18 * t, y + 11}, 8, 8};
  target_->FillEllipse(&knob, Brush(Rgb(0xFFFFFF)));
  DrawFocus(item, track, 11);
  AddItem(item, {left, y - 4, right, y + 26});
}

// The logo, 480 x 112 as in the preview. While Elvind installs, its three
// gusts stretch and the helium line in the middle is the progress bar.
void Window::DrawLogo(float top) {
  const float k = EaseInOut(stretch_.linear());
  const float stretch = stretch_.to() > 0 ? k : 1 - k;
  const float amount = page_ == Page::kStart ? 0 : progress_ * stretch;
  const float left = card_.left;

  D2D1_MATRIX_3X2_F base;
  target_->GetTransform(&base);
  const auto place = [&](float scale, float x, float y) {
    target_->SetTransform(D2D1::Matrix3x2F(
        base._11 * scale, 0, 0, base._22 * scale, base._31 + x * base._11,
        base._32 + y * base._22));
  };

  const float old_opacity = opacity_;
  place(kLogoScale, left, top);
  opacity_ = old_opacity * (1 - stretch);
  Fill({192, 12, 288, 108}, 21.6f, Rgb(0x0E1726));
  Outline({191.5f, 11.5f, 288.5f, 108.5f}, 22, Rgb(0xFFFFFF, .11f));
  opacity_ = old_opacity;

  const float x = Lerp(201.6f, 57, stretch);
  place(kLogoScale * .6f, left + x * kLogoScale, top + 24 * kLogoScale);
  const Color gust = Mix(Rgb(0xB4D8FF), theme_.gust, stretch);
  const Color helium = Mix(Rgb(0xB49BFF), theme_.helium, stretch);
  Color track = theme_.line;
  track.a = .9f * std::pow(stretch, 6.f);
  if (track.a > .01f) {
    Line(26, 60, 568, 60, track, 9);
  }

  // A gust: a line that curls at the end, up (sign -1) or down (1).
  const auto draw_gust = [&](float end, float y, float sign, float speed,
                             float dash, float gap) {
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(factory_->CreatePathGeometry(&path)) ||
        FAILED(path->Open(&sink))) {
      return;
    }
    sink->BeginFigure({26, y}, D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddLine({end, y});
    const D2D1_BEZIER_SEGMENT out = {{end + 11, y},
                                     {end + 15, y + 13 * sign},
                                     {end + 6, y + 19 * sign}};
    const D2D1_BEZIER_SEGMENT back = {{end, y + 23 * sign},
                                      {end - 7, y + 19 * sign},
                                      {end - 6, y + 13 * sign}};
    sink->AddBezier(&out);
    sink->AddBezier(&back);
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    sink->Close();
    target_->DrawGeometry(path.Get(), Brush(gust), 9, round_.Get());
    // A gleam that runs along it while Elvind installs.
    if (still_ || stretch < .01f) {
      return;
    }
    D2D1_STROKE_STYLE_PROPERTIES dashed = {};
    dashed.startCap = dashed.endCap = dashed.dashCap = D2D1_CAP_STYLE_ROUND;
    dashed.lineJoin = D2D1_LINE_JOIN_ROUND;
    dashed.miterLimit = 10;
    dashed.dashStyle = D2D1_DASH_STYLE_CUSTOM;
    // In stroke widths, and the stroke is 3.
    const std::array<float, 2> dashes = {dash / 3, gap / 3};
    dashed.dashOffset = static_cast<float>(
        -std::fmod((Now() - work_start_) * speed, dash + gap) / 3);
    ComPtr<ID2D1StrokeStyle> style;
    if (SUCCEEDED(factory_->CreateStrokeStyle(
            &dashed, dashes.data(), static_cast<UINT32>(dashes.size()),
            &style))) {
      const float shine = .75f * stretch * std::min(1.f, progress_ * 5);
      target_->DrawGeometry(path.Get(), Brush(Rgb(0xFFFFFF, shine)), 3,
                            style.Get());
    }
  };
  draw_gust(82 + 290 * amount, 36, -1, .16f, 26, 150);
  draw_gust(92 + 400 * amount, 84, 1, .22f, 34, 190);
  Line(26, 60, 68 + 500 * amount, 60, helium, 9);
  target_->SetTransform(&base);
}

// The options. Returns the height they need.
float Window::DrawPanel(float top) {
  const Strings& text = strings();
  const float left = card_.left + kPadding;
  const float right = card_.right - kPadding;
  const float width = right - left;
  float y = top;

  Text(text.options, {left, y, right - 40, y + 28}, 20, theme_.text, false,
       true);
  y += 40;

  // For whom.
  const D2D1_RECT_F scope = {left, y, right, y + 44};
  Fill(scope, 9, theme_.line);
  const float half = (width - 6) / 2;
  const float thumb = left + 3 + half * scope_.Get();
  Fill({thumb, y + 3, thumb + half, y + 41}, 7, theme_.card);
  const D2D1_RECT_F me = {left + 3, y + 3, left + 3 + half, y + 41};
  const D2D1_RECT_F all = {left + 3 + half, y + 3, right - 3, y + 41};
  Text(text.just_me, me, 14, theme_.text, true);
  Text(text.all_users, all, 14, theme_.text, true);
  DrawFocus(kJustMe, me, 7);
  DrawFocus(kAllUsers, all, 7);
  AddItem(kJustMe, me);
  AddItem(kAllUsers, all);
  y += 56;

  // The folder.
  ComPtr<IDWriteTextLayout> label =
      Layout(text.change_folder, 300, 14, false, false);
  DWRITE_TEXT_METRICS metrics = {};
  if (label) {
    label->GetMetrics(&metrics);
  }
  const D2D1_RECT_F change = {right - metrics.width - 34, y + 3, right, y + 37};
  Text(text.folder, {left, y, right, y + 18}, 13, theme_.soft, false);
  Text(FolderText(), {left, y + 19, change.left - 12, y + 40}, 14, theme_.text,
       false);
  const float old_opacity = opacity_;
  if (!Enabled(kFolder)) {
    opacity_ *= .45f;
  }
  Outline(change, 7, hover_ == kFolder && Enabled(kFolder) ? theme_.soft
                                                           : theme_.line);
  Text(text.change_folder, change, 14, theme_.text, true);
  opacity_ = old_opacity;
  if (Enabled(kFolder)) {
    DrawFocus(kFolder, change, 7);
    AddItem(kFolder, change);
  }
  y += 45;
  if (bad_folder_) {
    const float height = TextHeight(text.bad_folder, width, 13);
    Text(text.bad_folder, {left, y, right, y + height}, 13, theme_.error, false,
         false, true);
    y += height + 6;
  }
  const wchar_t* note =
      choices_.all_users ? text.note_all_users : text.note_just_me;
  const float note_height = TextHeight(note, width, 13);
  Text(note, {left, y, right, y + note_height}, 13, theme_.soft, false, false,
       true);
  y += note_height + 14;

  // The icons.
  Text(text.add_to, {left, y, right, y + 18}, 13, theme_.soft, false, true);
  y += 24;
  const float tile = (width - 16) / 3;
  DrawTile(kDesktop, {left, y, left + tile, y + 68}, text.desktop,
           choices_.desktop);
  DrawTile(kStartMenu, {left + tile + 8, y, left + 2 * tile + 8, y + 68},
           text.start_menu, choices_.start_menu);
  DrawTile(kTaskbar, {right - tile, y, right, y + 68}, text.taskbar,
           choices_.taskbar && !choices_.all_users);
  y += 80;

  DrawSwitch(kOpenWhenDone, y, text.open_when_done, choices_.open_when_done);
  y += 31;
  DrawSwitch(kStartWithWindows, y, text.start_with_windows,
             choices_.start_with_windows);
  y += 31;
  DrawSwitch(kUpdateAutomatically, y, text.update_automatically,
             choices_.update_automatically);
  y += 31;

  // The language.
  std::wstring language = text.language_name;
  if (choices_.language < 0) {
    language = std::wstring(text.same_as_windows) + L" (" + language + L")";
  }
  label = Layout(language, 400, 14, false, false);
  metrics = {};
  if (label) {
    label->GetMetrics(&metrics);
  }
  const D2D1_RECT_F menu = {right - metrics.width - 44, y, right, y + 34};
  Text(text.language, {left, y, menu.left - 8, y + 34}, 14, theme_.text, false);
  Outline(menu, 7, hover_ == kLanguage ? theme_.soft : theme_.line);
  Text(language, {menu.left + 12, y, menu.right - 28, y + 34}, 14, theme_.text,
       false);
  Line(right - 21, y + 15, right - 17, y + 19, theme_.soft, 1.6f);
  Line(right - 17, y + 19, right - 13, y + 15, theme_.soft, 1.6f);
  DrawFocus(kLanguage, menu, 7);
  AddItem(kLanguage, menu);
  y += 34;
  return y - top;
}

void Window::Draw() {
  const Strings& text = strings();
  const float open = open_.Get();
  constexpr float kTop = 26;
  constexpr float kCenter = kMargin + kWidth / 2;

  // The heights first: they need the texts, which can wrap.
  const float inner = kWidth - 2 * kPadding;
  const float note_height =
      TextHeight(choices_.all_users ? text.note_all_users : text.note_just_me,
                 inner, 13) +
      (bad_folder_ ? TextHeight(text.bad_folder, inner, 13) + 6 : 0);
  const float panel_height = 390 + note_height;
  std::wstring title = L"Elvind";
  std::wstring subtitle;
  const wchar_t* main = nullptr;
  std::wstring secondary;
  switch (page_) {
    case Page::kStart:
      subtitle = setup_.update ? std::wstring(text.update_subtitle)
                               : text.version + setup_.version +
                                     text.version_suffix;
      main = setup_.update ? text.update
             : choices_.all_users ? text.install_for_all
                                  : text.install;
      break;
    case Page::kWorking:
      title = setup_.update ? text.updating : text.installing;
      subtitle = progress_ < .66f   ? text.preparing
                 : progress_ < .93f ? text.copying
                                    : text.finishing;
      subtitle += L", " +
                  std::to_wstring(static_cast<int>(progress_ * 100)) + L"%";
      break;
    case Page::kDone:
      title = text.done;
      subtitle = choices_.open_when_done ? text.opening : text.ready;
      break;
    case Page::kReady:
      title = text.ready;
      subtitle = text.ready_subtitle;
      main = text.open_elvind;
      secondary = text.close;
      break;
    case Page::kFailed:
      title = text.failed;
      subtitle = failure_ == Result::kInUse          ? text.failed_in_use
                 : failure_ == Result::kNewerVersion ? text.failed_newer
                 : failure_ == Result::kBusy
                     ? text.failed_busy
                     : text.failed_generic + std::to_wstring(exit_code_);
      main = text.retry;
      secondary = text.close;
      break;
  }
  const float subtitle_height = TextHeight(subtitle, inner, 14);
  const float head_height = kLogoHeight + 10 + 32 + 4 + subtitle_height;
  // While it works there are no buttons, and the card is shorter.
  if (foot_.to() == 0) {
    foot_.Set(main ? 126 : 56);
  }
  foot_.Go(main ? 126 : 56, still_ ? 0 : kUnrollTime);
  const float foot_height = foot_.Get();
  static_assert(kTop + 390 + 90 + 126 <= kMaxHeight);
  const float height =
      kTop + Lerp(head_height, panel_height, open) + foot_height;

  const float middle = kMargin + kMaxHeight / 2;
  card_ = {kMargin, std::round(middle - height / 2), kMargin + kWidth,
           std::round(middle + height / 2)};

  // The shadow, 12 lower than the card: equal layers, thicker around its edge
  // and thinner far from it, as in a blurred one (the inverse of smoothstep).
  constexpr int kShadowLayers = 32;
  constexpr float kShadowDrop = 12;
  for (int i = 0; i < kShadowLayers; ++i) {
    const float part = (i + .5f) / kShadowLayers;
    const float spread = 64 * std::sin(std::asin(1 - 2 * part) / 3);
    if (spread < -kShadowDrop) {
      break;  // All under the card.
    }
    Fill({card_.left - spread, card_.top - spread + kShadowDrop,
          card_.right + spread, card_.bottom + spread + kShadowDrop},
         std::max(0.f, kRadius + spread), Rgb(0, 4 / 255.f));
  }
  Fill({card_.left - 1, card_.top - 1, card_.right + 1, card_.bottom + 1},
       kRadius + 1, Rgb(0, .14f));
  Fill(card_, kRadius, theme_.card);

  areas_.clear();
  const float y = card_.top + kTop;
  if (open < 1) {
    const D2D1_RECT_F clip = {card_.left, card_.top, card_.right,
                              y + Lerp(head_height, 0, open)};
    target_->PushAxisAlignedClip(&clip, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    opacity_ = 1 - open;
    DrawLogo(y);
    // The words come with their page.
    opacity_ *= page_change_.Get();
    float line = y + kLogoHeight + 10;
    Text(title, {card_.left + 20, line, card_.right - 20, line + 32}, 26,
         theme_.text, true, true);
    line += 36;
    Text(subtitle,
         {card_.left + kPadding, line, card_.right - kPadding, line + 60}, 14,
         theme_.soft, true, false, true);
    opacity_ = 1;
    target_->PopAxisAlignedClip();
  }
  if (open > 0) {
    const D2D1_RECT_F clip = {card_.left, card_.top, card_.right,
                              y + panel_height * open};
    target_->PushAxisAlignedClip(&clip, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    opacity_ = open;
    DrawPanel(y);
    opacity_ = 1;
    target_->PopAxisAlignedClip();
  }

  const float foot = card_.bottom - foot_height;
  if (main) {
    opacity_ = page_ == Page::kStart ? 1 : page_change_.Get();
    ComPtr<IDWriteTextLayout> label = Layout(main, 460, 16, true, false);
    DWRITE_TEXT_METRICS metrics = {};
    if (label) {
      label->GetMetrics(&metrics);
    }
    const float half = metrics.width / 2 + 44;
    DrawButton(kMain, {kCenter - half, foot + 20, kCenter + half, foot + 66},
               main);
    const D2D1_RECT_F row = {card_.left + kPadding, foot + 74,
                             card_.right - kPadding, foot + 110};
    if (page_ == Page::kStart && setup_.update) {
      Text(FolderText(), row, 13, theme_.soft, true);
    } else {
      const bool options = page_ == Page::kStart;
      if (options) {
        secondary = open_.to() > 0 ? text.close_options : text.options;
      }
      label = Layout(secondary, 460, 14, false, false);
      metrics = {};
      if (label) {
        label->GetMetrics(&metrics);
      }
      const float extra = options ? 18 : 0;
      const float start = kCenter - (metrics.width + extra) / 2;
      const Color ink = hover_ == kSecondary ? theme_.text : theme_.soft;
      Text(secondary, {start, row.top, start + metrics.width + 2, row.bottom},
           14, ink, false);
      if (options) {  // The arrow turns over as the options open.
        const float ax = start + metrics.width + 12;
        const float ay = (row.top + row.bottom) / 2 + 1;
        const float dy = 2 * (1 - 2 * open);
        Line(ax - 4, ay - dy, ax, ay + dy, ink, 1.6f);
        Line(ax, ay + dy, ax + 4, ay - dy, ink, 1.6f);
      }
      const D2D1_RECT_F area = {start - 14, row.top,
                                start + metrics.width + extra + 14,
                                row.bottom};
      DrawFocus(kSecondary, area, 8);
      AddItem(kSecondary, area);
    }
    opacity_ = 1;
  }

  if (page_ != Page::kWorking && page_ != Page::kDone) {
    const D2D1_RECT_F box = {card_.right - 46, card_.top, card_.right,
                             card_.top + 36};
    const float cx = card_.right - 23;
    const float cy = card_.top + 18;
    if (hover_ == kCloseBox) {
      Fill({box.left + 6, box.top + 5, box.right - 7, box.bottom - 3}, 6,
           Rgb(0xC42B1C));
    }
    const Color ink = hover_ == kCloseBox ? Rgb(0xFFFFFF) : theme_.soft;
    Line(cx - 4, cy - 3, cx + 4, cy + 5, ink, 1.2f);
    Line(cx + 4, cy - 3, cx - 4, cy + 5, ink, 1.2f);
    DrawFocus(kCloseBox,
              {box.left + 9, box.top + 8, box.right - 10, box.bottom - 6}, 5);
    AddItem(kCloseBox, box);
  }
}

// Two rounds of box blur, close to a Gaussian one. Only when the window opens
// and closes, and only on the rows around the card: at 150% and more the
// whole bitmap would not be ready for every frame. The vertical blur also goes
// row by row, which is much faster than following each column down.
void Window::Blur(int radius) {
  if (radius < 1) {
    return;
  }
  const int width = size_.cx;
  const int channels = width * 4;
  // The shadow, and the window slightly larger while it leaves.
  const float around = (kMargin + 14) * scale_ + 2 * radius;
  const int top =
      std::max(0, static_cast<int>(card_.top * scale_ - around));
  const int bottom =
      std::min(static_cast<int>(size_.cy),
               static_cast<int>(card_.bottom * scale_ + around));
  const int rows = bottom - top;
  if (rows < 1) {
    return;
  }
  const uint32_t weight = 65536 / (2 * radius + 1);
  uint8_t* const image = reinterpret_cast<uint8_t*>(pixels_ + top * width);
  blur_copy_.resize(static_cast<size_t>(rows) * channels);
  blur_sums_.resize(channels);
  for (int round = 0; round < 2; ++round) {
    // Across: from the image to the copy.
    for (int y = 0; y < rows; ++y) {
      const uint8_t* const from = image + y * channels;
      uint8_t* const to = blur_copy_.data() + y * channels;
      std::array<uint32_t, 4> sum = {};
      for (int x = -radius; x < width; ++x) {
        const int in = (x + radius) * 4;
        const int out = (x - radius - 1) * 4;
        for (int c = 0; c < 4; ++c) {
          sum[c] += in < channels ? from[in + c] : 0;
          sum[c] -= out >= 0 ? from[out + c] : 0;
          if (x >= 0) {
            to[x * 4 + c] = static_cast<uint8_t>((sum[c] * weight) >> 16);
          }
        }
      }
    }
    // Down: from the copy back to the image.
    std::fill(blur_sums_.begin(), blur_sums_.end(), 0u);
    uint32_t* const sums = blur_sums_.data();
    for (int y = -radius; y < rows; ++y) {
      if (y + radius < rows) {
        const uint8_t* const in = blur_copy_.data() + (y + radius) * channels;
        for (int i = 0; i < channels; ++i) {
          sums[i] += in[i];
        }
      }
      if (y - radius - 1 >= 0) {
        const uint8_t* const out =
            blur_copy_.data() + (y - radius - 1) * channels;
        for (int i = 0; i < channels; ++i) {
          sums[i] -= out[i];
        }
      }
      if (y >= 0) {
        uint8_t* const to = image + y * channels;
        for (int i = 0; i < channels; ++i) {
          to[i] = static_cast<uint8_t>((sums[i] * weight) >> 16);
        }
      }
    }
  }
}

void Window::Render() {
  const RECT bounds = {0, 0, size_.cx, size_.cy};
  if (!window_ || FAILED(target_->BindDC(dc_, &bounds))) {
    return;
  }
  const float entering = enter_.Get();
  const float leaving = leave_.Get();
  // Comes into focus from slightly smaller, leaves slightly larger.
  const float zoom = scale_ * Lerp(.97f, 1, entering) * Lerp(1, 1.04f, leaving);
  target_->BeginDraw();
  const D2D1_COLOR_F clear = {0, 0, 0, 0};
  target_->Clear(&clear);
  target_->SetTransform(D2D1::Matrix3x2F(
      zoom, 0, 0, zoom, (size_.cx - zoom * (kWidth + 2 * kMargin)) / 2,
      (size_.cy - zoom * (kMaxHeight + 2 * kMargin)) / 2));
  Draw();
  target_->SetTransform(D2D1::Matrix3x2F::Identity());
  if (target_->EndDraw() == static_cast<HRESULT>(D2DERR_RECREATE_TARGET)) {
    brush_.Reset();
    target_.Reset();
    CreateGraphics();
    dirty_ = true;
    return;
  }
  ::GdiFlush();
  if (!still_) {
    Blur(static_cast<int>(
        std::round(scale_ * (10 * (1 - entering) + 9 * leaving))));
  }

  POINT source = {};
  SIZE size = size_;
  BLENDFUNCTION blend = {AC_SRC_OVER, 0,
                         static_cast<BYTE>(std::lround(
                             255 * entering * (1 - leaving))),
                         AC_SRC_ALPHA};
  ::UpdateLayeredWindow(window_, nullptr, nullptr, &size, dc_, &source, 0,
                        &blend, ULW_ALPHA);
}

// ------------------------------------------------------------------ input --

bool Window::Enabled(Item item) const {
  switch (item) {
    case kFolder:
    case kTaskbar:
      // For everyone the folder is Program Files, and Windows has no taskbar
      // shared by all the users.
      return !choices_.all_users;
    default:
      return true;
  }
}

Item Window::HitTest(LPARAM lparam) const {
  if (enter_.moving() || leave_.to() > 0) {
    return kNone;
  }
  const float x = GET_X_LPARAM(lparam) / scale_;
  const float y = GET_Y_LPARAM(lparam) / scale_;
  for (auto it = areas_.rbegin(); it != areas_.rend(); ++it) {
    if (x >= it->rect.left && x < it->rect.right && y >= it->rect.top &&
        y < it->rect.bottom) {
      return it->item;
    }
  }
  return kNone;
}

void Window::SetHover(Item item) {
  if (hover_ != item) {
    hover_ = item;
    dirty_ = true;
  }
}

void Window::MoveFocus(int direction) {
  std::vector<Item> items;
  for (const Area& area : areas_) {
    items.push_back(area.item);
  }
  if (items.empty()) {
    return;
  }
  std::sort(items.begin(), items.end());
  const auto at = std::find(items.begin(), items.end(), focus_);
  const int count = static_cast<int>(items.size());
  int index = at == items.end() ? 0
              : !show_focus_
                  ? static_cast<int>(at - items.begin())
                  : static_cast<int>(at - items.begin()) + direction;
  focus_ = items[(index + count) % count];
  show_focus_ = true;
  dirty_ = true;
}

void Window::OpenOptions(bool open) {
  open_.Go(open ? 1 : 0, still_ ? 0 : kUnrollTime);
  dirty_ = true;
}

void Window::Press(Item item) {
  if (!Enabled(item)) {
    return;
  }
  dirty_ = true;
  const double time = still_ ? 0 : 220;
  const auto flip = [&](bool& value) {
    value = !value;
    on_[item].Go(value, time);
  };
  switch (item) {
    case kJustMe:
    case kAllUsers:
      choices_.all_users = item == kAllUsers;
      bad_folder_ = false;
      scope_.Go(choices_.all_users, still_ ? 0 : 280);
      on_[kTaskbar].Go(choices_.taskbar && !choices_.all_users, time);
      break;
    case kFolder:
      PickFolder();
      break;
    case kDesktop:
      flip(choices_.desktop);
      break;
    case kStartMenu:
      flip(choices_.start_menu);
      // Windows pins to the taskbar the icon that is in the Start menu.
      if (!choices_.start_menu) {
        choices_.taskbar = false;
        on_[kTaskbar].Go(0, time);
      }
      break;
    case kTaskbar:
      flip(choices_.taskbar);
      if (choices_.taskbar) {
        choices_.start_menu = true;
        on_[kStartMenu].Go(1, time);
      }
      break;
    case kOpenWhenDone:
      flip(choices_.open_when_done);
      break;
    case kStartWithWindows:
      flip(choices_.start_with_windows);
      break;
    case kUpdateAutomatically:
      flip(choices_.update_automatically);
      break;
    case kLanguage:
      PickLanguage();
      break;
    case kMain:
      if (page_ == Page::kReady) {
        delegate_->OpenElvind();
        Leave(0);
      } else {
        Install();
      }
      break;
    case kSecondary:
      if (page_ == Page::kStart) {
        OpenOptions(open_.to() == 0);
      } else {
        Leave(result_code_);
      }
      break;
    case kCloseBox:
      Leave(result_code_);
      break;
    case kNone:
    case kItemCount:
      break;
  }
}

void Window::PickFolder() {
  ComPtr<IFileOpenDialog> dialog;
  if (FAILED(::CoCreateInstance(CLSID_FileOpenDialog, nullptr,
                                CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
    return;
  }
  DWORD options = 0;
  dialog->GetOptions(&options);
  dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM |
                     FOS_PATHMUSTEXIST | FOS_DONTADDTORECENT);
  dialog->SetTitle(strings().pick_folder);
  ComPtr<IShellItem> item;
  wchar_t* path = nullptr;
  if (FAILED(dialog->Show(window_)) || FAILED(dialog->GetResult(&item)) ||
      FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
    return;
  }
  const std::wstring folder = delegate_->CheckFolder(path);
  ::CoTaskMemFree(path);
  bad_folder_ = folder.empty();
  if (!folder.empty()) {
    choices_.folder = folder;
  }
}

void Window::PickLanguage() {
  HMENU menu = ::CreatePopupMenu();
  if (!menu) {
    return;
  }
  const std::wstring same =
      std::wstring(strings().same_as_windows) + L" (" +
      kStrings[FindLanguage(setup_.windows_locale)].language_name + L")";
  ::AppendMenuW(menu, MF_STRING | (choices_.language < 0 ? MF_CHECKED : 0), 1,
                same.c_str());
  ::AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  for (size_t i = 0; i < kStrings.size(); ++i) {
    const bool chosen = choices_.language == static_cast<int>(i);
    ::AppendMenuW(menu, MF_STRING | (chosen ? MF_CHECKED : 0), i + 2,
                  kStrings[i].language_name);
  }
  POINT at = {};
  for (const Area& area : areas_) {
    if (area.item == kLanguage) {
      at = {static_cast<LONG>(area.rect.right * scale_),
            static_cast<LONG>(area.rect.bottom * scale_)};
    }
  }
  ::ClientToScreen(window_, &at);
  const int chosen = ::TrackPopupMenu(
      menu, TPM_RIGHTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY, at.x,
      at.y, 0, window_, nullptr);
  ::DestroyMenu(menu);
  if (chosen > 0) {
    choices_.language = chosen - 2;  // 1 is Windows' language: -1.
    dirty_ = true;
  }
}

void Window::Install() {
  Result result = Result::kFailed;
  process_ = delegate_->StartInstall(window_, choices_, &result);
  if (!process_ && result == Result::kCancelled) {
    return;  // No to Windows' administrator prompt: nothing changes.
  }
  OpenOptions(false);
  hover_ = kNone;
  show_focus_ = false;
  page_change_.Set(0);
  page_change_.Go(1, still_ ? 0 : kUnrollTime);
  if (!process_) {
    page_ = Page::kFailed;
    failure_ = result;
    exit_code_ = ::GetLastError();
    result_code_ = -1;
  } else {
    page_ = Page::kWorking;
    progress_ = 0;
    stage_ = 0;
    work_start_ = stage_start_ = last_step_ = Now();
    stretch_.Set(0);
    stretch_.Go(1, still_ ? 0 : kStretchTime);
  }
  Announce();
  dirty_ = true;
}

LRESULT CALLBACK Window::Procedure(HWND window,
                                   UINT message,
                                   WPARAM wparam,
                                   LPARAM lparam) {
  if (message == WM_NCCREATE) {
    auto* self = static_cast<Window*>(
        reinterpret_cast<CREATESTRUCTW*>(lparam)->lpCreateParams);
    self->window_ = window;
    ::SetWindowLongPtrW(window, GWLP_USERDATA,
                        reinterpret_cast<LONG_PTR>(self));
  }
  auto* self =
      reinterpret_cast<Window*>(::GetWindowLongPtrW(window, GWLP_USERDATA));
  return self ? self->Handle(message, wparam, lparam)
              : ::DefWindowProcW(window, message, wparam, lparam);
}

LRESULT Window::Handle(UINT message, WPARAM wparam, LPARAM lparam) {
  const bool busy = page_ == Page::kWorking || page_ == Page::kDone;
  switch (message) {
    case kStageMessage:
      // Stages only go forward.
      if (page_ == Page::kWorking && !installed_ && wparam > stage_ &&
          wparam < kStages.size() - 1) {
        stage_ = wparam;
        stage_start_ = Now();
      }
      return 0;
    case WM_MOUSEMOVE:
      if (!tracking_) {
        TRACKMOUSEEVENT track = {sizeof(track), TME_LEAVE, window_, 0};
        tracking_ = ::TrackMouseEvent(&track);
      }
      SetHover(HitTest(lparam));
      return 0;
    case WM_MOUSELEAVE:
      tracking_ = false;
      SetHover(kNone);
      return 0;
    case WM_SETCURSOR:
      ::SetCursor(::LoadCursorW(
          nullptr, hover_ == kNone || hover_ == kCloseBox ? IDC_ARROW
                                                          : IDC_HAND));
      return TRUE;
    case WM_LBUTTONDOWN:
      show_focus_ = false;
      dirty_ = true;
      pressed_ = HitTest(lparam);
      if (pressed_ == kNone) {
        // Anywhere else moves the window.
        ::ReleaseCapture();
        ::SendMessageW(window_, WM_NCLBUTTONDOWN, HTCAPTION, 0);
      } else {
        ::SetCapture(window_);
      }
      return 0;
    case WM_LBUTTONUP: {
      ::ReleaseCapture();
      const Item item = HitTest(lparam);
      const Item pressed = pressed_;
      pressed_ = kNone;
      if (item != kNone && item == pressed) {
        focus_ = item;
        Press(item);
      }
      return 0;
    }
    case WM_KEYDOWN:
      if (busy || leave_.to() > 0) {
        return 0;
      }
      switch (wparam) {
        case VK_TAB:
          MoveFocus(::GetKeyState(VK_SHIFT) < 0 ? -1 : 1);
          break;
        case VK_LEFT:
        case VK_UP:
          MoveFocus(-1);
          break;
        case VK_RIGHT:
        case VK_DOWN:
          MoveFocus(1);
          break;
        case VK_RETURN:
          Press(show_focus_ ? focus_ : kMain);
          break;
        case VK_SPACE:
          if (show_focus_) {
            Press(focus_);
          }
          break;
        case VK_ESCAPE:
          if (page_ == Page::kStart && open_.to() > 0) {
            focus_ = kSecondary;
            OpenOptions(false);
          } else {
            Press(kCloseBox);
          }
          break;
      }
      return 0;
    case WM_CLOSE:
      // Stopping halfway would leave Elvind half installed.
      if (!busy) {
        Leave(result_code_);
      }
      return 0;
    case WM_DPICHANGED: {
      const RECT* place = reinterpret_cast<const RECT*>(lparam);
      ::SetWindowPos(window_, nullptr, place->left, place->top, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
      SetDpi(LOWORD(wparam));
      return 0;
    }
    case WM_SETTINGCHANGE:
      light_ = ReadLightTheme();
      theme_ = light_ ? kLight : kDark;
      dirty_ = true;
      return 0;
    case WM_ERASEBKGND:
      return 1;
  }
  return ::DefWindowProcW(window_, message, wparam, lparam);
}

}  // namespace

int RunInstallerWindow(HINSTANCE instance,
                       const Setup& setup,
                       Delegate* delegate) {
  return std::make_unique<Window>(instance, setup, delegate)->Run();
}

}  // namespace elvind::installer_window

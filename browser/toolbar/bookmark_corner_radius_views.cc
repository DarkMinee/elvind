// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/toolbar/bookmark_corner_radius_views.h"

#include <memory>

#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "elvind/toolbar/bookmark_bar_prefs.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"

namespace elvind::toolbar {

int GetBookmarkCornerRadiusForView(const views::View* view) {
  const views::Widget* const widget = view ? view->GetWidget() : nullptr;
  const views::Widget* const top_level =
      widget ? widget->GetTopLevelWidget() : nullptr;
  BrowserView* const browser_view =
      top_level ? BrowserView::GetBrowserViewForNativeWindow(
                      top_level->GetNativeWindow())
                : nullptr;
  Profile* const profile = browser_view ? browser_view->GetProfile() : nullptr;
  return GetBookmarkCornerRadius(profile ? profile->GetPrefs() : nullptr);
}

SkPath BookmarkHighlightPathGenerator::GetHighlightPath(
    const views::View* view) {
  const int radius = GetBookmarkCornerRadiusForView(view);
  return SkPath::RRect(SkRRect::MakeRectXY(
      gfx::RectToSkRect(view->GetLocalBounds()), radius, radius));
}

void InstallBookmarkHighlight(views::View* view) {
  views::HighlightPathGenerator::Install(
      view, std::make_unique<BookmarkHighlightPathGenerator>());
}

}  // namespace elvind::toolbar

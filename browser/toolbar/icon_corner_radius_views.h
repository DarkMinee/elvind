// Copyright The Elvind Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// The icon corner radius (icon_corner_radius.h) for a view in a browser
// window, read from the window's profile. Header only; for files under
// chrome/browser/ui/views.

#ifndef ELVIND_TOOLBAR_ICON_CORNER_RADIUS_VIEWS_H_
#define ELVIND_TOOLBAR_ICON_CORNER_RADIUS_VIEWS_H_

#include <algorithm>

#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "elvind/toolbar/icon_corner_radius.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"

namespace elvind::toolbar {

// The radius chosen in Settings, at most `max_radius` (Chromium's own radius
// for the view, usually a circle). Views outside a browser window keep
// `max_radius`.
inline int GetIconCornerRadiusForView(const views::View* view,
                                      int max_radius) {
  const views::Widget* const widget = view ? view->GetWidget() : nullptr;
  const views::Widget* const top_level =
      widget ? widget->GetTopLevelWidget() : nullptr;
  BrowserView* const browser_view =
      top_level ? BrowserView::GetBrowserViewForNativeWindow(
                      top_level->GetNativeWindow())
                : nullptr;
  Profile* const profile = browser_view ? browser_view->GetProfile() : nullptr;
  if (!profile) {
    return max_radius;
  }
  return std::min(GetIconCornerRadius(profile->GetPrefs()), max_radius);
}

}  // namespace elvind::toolbar

#endif  // ELVIND_TOOLBAR_ICON_CORNER_RADIUS_VIEWS_H_

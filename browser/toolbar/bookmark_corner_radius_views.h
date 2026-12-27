// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The bookmark corner radius (bookmark_bar_prefs.h) for a button of the
// bookmarks bar, and its highlight with that radius.

#ifndef ELVIND_TOOLBAR_BOOKMARK_CORNER_RADIUS_VIEWS_H_
#define ELVIND_TOOLBAR_BOOKMARK_CORNER_RADIUS_VIEWS_H_

#include "third_party/skia/include/core/SkPath.h"
#include "ui/views/controls/highlight_path_generator.h"

namespace views {
class View;
}  // namespace views

namespace elvind::toolbar {

int GetBookmarkCornerRadiusForView(const views::View* view);

class BookmarkHighlightPathGenerator : public views::HighlightPathGenerator {
 public:
  SkPath GetHighlightPath(const views::View* view) override;
};

void InstallBookmarkHighlight(views::View* view);

}  // namespace elvind::toolbar

#endif  // ELVIND_TOOLBAR_BOOKMARK_CORNER_RADIUS_VIEWS_H_

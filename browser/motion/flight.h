// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// A small object that flies over a browser window with a short Elio trail
// (ADR 10): the download comet and the bookmark star. It is painted in a
// layer of its own on top of the window, above the page, and goes away by
// itself when it has landed or when the window closes.

#ifndef ELVIND_MOTION_FLIGHT_H_
#define ELVIND_MOTION_FLIGHT_H_

#include "base/functional/callback.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/image/image_skia.h"

namespace gfx {
struct VectorIcon;
}  // namespace gfx

namespace views {
class View;
class Widget;
}  // namespace views

namespace elvind::motion {

enum class FlightKind {
  // "Cometa": a small comet on a nearly straight path with a slight curve
  // that changes every time; the mouse pointer pushes it aside a little;
  // it straightens in the last ~120 px and goes in.
  kComet,
  // "Stella cometa": a star filled with the Elio gradient, in a straight
  // line (560 ms, ease-out), landing calmly with a faint glow.
  kStar,
};

// `from` and `to` are in screen coordinates. `on_landed` runs when the
// object arrives (not if the window closes first).
void Fly(views::Widget* widget,
         FlightKind kind,
         const gfx::Point& from,
         const gfx::Point& to,
         base::OnceClosure on_landed = base::OnceClosure());

// `icon` filled with the Elio gradient, from violet (top left) to peach: the
// star of a bookmarked page.
gfx::ImageSkia ElioIcon(const gfx::VectorIcon& icon, int size);

// A small icon is squashed for a moment, narrower and taller, and is itself
// again (450 ms, no bounce): the star when the page is bookmarked.
void Squash(views::View* icon);

}  // namespace elvind::motion

#endif  // ELVIND_MOTION_FLIGHT_H_

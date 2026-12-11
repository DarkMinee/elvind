// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The loading icon in the tab (ADR 10, "Elio che si chiude: respiro"):
//  - waiting: a faint violet arc turns slowly counter-clockwise (1.5 s);
//  - loading: a thin Elio-gradient arc turns (1.55 s) while it breathes
//    (5 to 28 of 38, 1.85 s);
//  - done: the arc closes into a ring where it is (300 ms), the ring widens
//    x1.6 and fades (380 ms) while the site icon comes into focus in the
//    middle (blur 4 px to 0, scale 0.7 to 1, 360 ms).

#ifndef ELVIND_TABS_THROBBER_H_
#define ELVIND_TABS_THROBBER_H_

#include "base/time/time.h"

namespace gfx {
class Canvas;
class ImageSkia;
class Rect;
}  // namespace gfx

namespace elvind::tabs {

// Where the arc was last painted, so that "done" starts from there.
struct ArcState {
  float start = -90;  // Degrees.
  float sweep = 60;
};

inline constexpr base::TimeDelta kThrobberDoneDuration =
    base::Milliseconds(680);

void PaintThrobberWaiting(gfx::Canvas* canvas,
                          const gfx::Rect& bounds,
                          base::TimeDelta elapsed,
                          ArcState* state);

void PaintThrobberLoading(gfx::Canvas* canvas,
                          const gfx::Rect& bounds,
                          base::TimeDelta elapsed,
                          ArcState* state);

// The ring of "done", `elapsed` since the load ended.
void PaintThrobberDone(gfx::Canvas* canvas,
                       const gfx::Rect& bounds,
                       base::TimeDelta elapsed,
                       const ArcState& state);

// The site icon during "done": nothing before the ring has closed, then it
// comes into focus. Returns false if it is not to be painted yet.
bool PaintFaviconDone(gfx::Canvas* canvas,
                      const gfx::ImageSkia& icon,
                      const gfx::Rect& bounds,
                      base::TimeDelta elapsed);

}  // namespace elvind::tabs

#endif  // ELVIND_TABS_THROBBER_H_

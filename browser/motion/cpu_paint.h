// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Small drawings that need no shader of their own (ADR 10).
//
// The first time a gradient or a blur is painted, the GPU process compiles a
// shader for it, and nothing moves on the screen for 100-250 ms. The ones of
// the top bar came one after the other at the first start and after every
// update of Chromium. Painted here, on the CPU, they reach the GPU as plain
// images, which it already knows how to draw. For small areas only: every
// frame of an animation is painted and uploaded again.

#ifndef ELVIND_MOTION_CPU_PAINT_H_
#define ELVIND_MOTION_CPU_PAINT_H_

#include "base/functional/function_ref.h"

namespace gfx {
class Canvas;
class Rect;
}  // namespace gfx

namespace elvind::motion {

// Runs `paint` on a canvas in memory with the coordinates of `canvas`, and
// draws on `canvas` what it painted within `area`.
void PaintOnCpu(gfx::Canvas* canvas,
                const gfx::Rect& area,
                base::FunctionRef<void(gfx::Canvas*)> paint);

}  // namespace elvind::motion

#endif  // ELVIND_MOTION_CPU_PAINT_H_

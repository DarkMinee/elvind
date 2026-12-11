// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Elvind's motion tokens (ADR 10, section 1). Every animation in Elvind takes
// its duration and curve from here; none is written anywhere else.
//
// The pages of the browser (Settings, extensions...) use the same values from
// ui/webui/resources/cr_elements/elvind_motion.ts (added by
// patches/elvind/motion-webui-tokens.patch). scripts/check-motion-tokens.py,
// run by the CI, fails when the two disagree. Header only, so that the
// Chromium files that use it need no new build dependency.

#ifndef ELVIND_MOTION_MOTION_TOKENS_H_
#define ELVIND_MOTION_MOTION_TOKENS_H_

#include <cstdint>

#include "base/time/time.h"

namespace elvind::motion {

// Durations.
inline constexpr base::TimeDelta kInstant = base::Milliseconds(0);
// Press, small exits.
inline constexpr base::TimeDelta kQuick = base::Milliseconds(90);
// Delay between rows that unroll one after another.
inline constexpr base::TimeDelta kStagger = base::Milliseconds(35);
// Highlight gliding between rows, small state changes, closing a list.
inline constexpr base::TimeDelta kShort = base::Milliseconds(200);
// Lists and menus unrolling, side panel content.
inline constexpr base::TimeDelta kMedium = base::Milliseconds(300);
// Address bar widening, panels, switches.
inline constexpr base::TimeDelta kLong = base::Milliseconds(380);
// Flights (bookmark star).
inline constexpr base::TimeDelta kExtraLong = base::Milliseconds(560);

// The longest fade kept when the user asks for reduced motion.
inline constexpr base::TimeDelta kReducedFade = base::Milliseconds(100);

// A cubic Bézier curve, as in CSS cubic-bezier(x1, y1, x2, y2).
struct Curve {
  double x1;
  double y1;
  double x2;
  double y2;
};

// Elvind's default: moving, widening, unrolling.
inline constexpr Curve kSoft = {0.2, 0.8, 0.2, 1.0};
// Small moves between two places.
inline constexpr Curve kStandard = {0.2, 0.0, 0.0, 1.0};
// Things that leave or fold up.
inline constexpr Curve kExit = {0.4, 0.0, 1.0, 1.0};
// Drop shapes (switches).
inline constexpr Curve kDrop = {0.3, 0.7, 0.3, 1.0};

// Springs: critically damped, never overshoot (ADR 10: no bounce anywhere).
struct Spring {
  double stiffness;
  double damping;
};
inline constexpr Spring kCalm = {600, 49};
// Angular frequency of the spring that follows a moving target (scroll to a
// find result), in radians per second, and its top speed in px per second.
inline constexpr double kFollowOmega = 12;
inline constexpr double kFollowMaxSpeed = 4200;

// The Elio gradient, from violet to peach (logo, shield, switches).
inline constexpr uint32_t kElioViolet = 0xFF8B5CF6;
inline constexpr uint32_t kElioPeach = 0xFFFFA985;

}  // namespace elvind::motion

#endif  // ELVIND_MOTION_MOTION_TOKENS_H_

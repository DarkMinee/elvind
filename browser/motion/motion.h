// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Whether Elvind's animations run (ADR 10), and the curves of motion_tokens.h
// as gfx::Tween types, for the native interface (Views).

#ifndef ELVIND_MOTION_MOTION_H_
#define ELVIND_MOTION_MOTION_H_

#include "base/component_export.h"
#include "base/feature_list.h"
#include "ui/gfx/animation/tween.h"

namespace elvind::motion {

// On by default. --disable-features=ElvindMotion brings back Chromium's own
// animations, for comparison.
COMPONENT_EXPORT(ELVIND_MOTION) BASE_DECLARE_FEATURE(kElvindMotion);

// Whether Elvind's animations run: the feature is on and Windows "Show
// animations" is on.
COMPONENT_EXPORT(ELVIND_MOTION) bool ShouldAnimate();

// The curves of motion_tokens.h (kSoft, kExit, kDrop, kStandard).
inline constexpr gfx::Tween::Type kSoftTween = gfx::Tween::ELVIND_SOFT;
inline constexpr gfx::Tween::Type kExitTween = gfx::Tween::FAST_OUT_LINEAR_IN;
inline constexpr gfx::Tween::Type kDropTween = gfx::Tween::ELVIND_DROP;

}  // namespace elvind::motion

#endif  // ELVIND_MOTION_MOTION_H_

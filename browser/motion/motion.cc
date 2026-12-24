// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/motion/motion.h"

#include "ui/gfx/animation/animation.h"

namespace elvind::motion {

BASE_FEATURE(kElvindMotion, base::FEATURE_ENABLED_BY_DEFAULT);

bool ShouldAnimate() {
  return base::FeatureList::IsEnabled(kElvindMotion) &&
         gfx::Animation::ShouldRenderRichAnimation() &&
         // Also with --force-prefers-reduced-motion, to try it.
         !gfx::Animation::PrefersReducedMotion();
}

}  // namespace elvind::motion

// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/motion/per_frame.h"

#include <memory>

#include "base/location.h"
#include "base/memory/scoped_refptr.h"
#include "ui/gfx/animation/animation.h"
#include "ui/gfx/animation/animation_container.h"
#include "ui/views/animation/compositor_animation_runner.h"
#include "ui/views/widget/widget.h"

namespace elvind::motion {

void StepPerFrame(gfx::Animation& animation, views::Widget* widget) {
  if (!widget || !widget->GetCompositor()) {
    return;
  }
  auto container = base::MakeRefCounted<gfx::AnimationContainer>();
  container->SetAnimationRunner(
      std::make_unique<views::CompositorAnimationRunner>(widget, FROM_HERE));
  animation.SetContainer(container.get());
}

}  // namespace elvind::motion

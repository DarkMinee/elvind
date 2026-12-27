// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// An animation painted by hand takes one step per frame of the screen, like the
// compositor's own: the default timer has 60 uneven steps per second.

#ifndef ELVIND_MOTION_PER_FRAME_H_
#define ELVIND_MOTION_PER_FRAME_H_

namespace gfx {
class Animation;
}  // namespace gfx

namespace views {
class Widget;
}  // namespace views

namespace elvind::motion {

// Call it before the animation starts. Nothing if `widget` is null.
void StepPerFrame(gfx::Animation& animation, views::Widget* widget);

}  // namespace elvind::motion

#endif  // ELVIND_MOTION_PER_FRAME_H_

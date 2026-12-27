// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// A button that is added to a row or taken away from it grows or shrinks in
// place while it fades: the others make room little by little.

#ifndef ELVIND_TOOLBAR_APPEAR_H_
#define ELVIND_TOOLBAR_APPEAR_H_

#include "ui/gfx/geometry/insets.h"

namespace views {
class View;
}  // namespace views

namespace elvind::toolbar {

// Like `view->SetVisible(shown)`, with the animation. At once if the window is
// not on screen yet or animations are off. `view` must be in a FlexLayout.
void SetShown(views::View* view, bool shown);

// `companion`, a separator in the same row, comes and goes with `view`, in the
// same movement.
void SetCompanion(views::View* view, views::View* companion);

// The room that `view` does not take yet, or any more, while it comes or goes;
// 0 when it stands still.
int GetMissingRoom(const views::View* view);

// The part of the internal padding of `view` that only takes room away while it
// comes or goes: a toolbar button adds its padding to its insets, and must
// leave this out, or its size would change.
gfx::Insets GetAddedPadding(const views::View* view);

}  // namespace elvind::toolbar

#endif  // ELVIND_TOOLBAR_APPEAR_H_

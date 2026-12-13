// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// A button that is added to a row or taken away from it grows or shrinks in
// place while it fades: the others make room little by little.

#ifndef ELVIND_TOOLBAR_APPEAR_H_
#define ELVIND_TOOLBAR_APPEAR_H_

namespace views {
class View;
}  // namespace views

namespace elvind::toolbar {

// Like `view->SetVisible(shown)`, with the animation. At once if the window is
// not on screen yet or animations are off. `view` must be in a FlexLayout.
void SetShown(views::View* view, bool shown);

}  // namespace elvind::toolbar

#endif  // ELVIND_TOOLBAR_APPEAR_H_

// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The loading line (ADR 10, "Barra curata + frecce + linea", nav-linea): a
// thin Elio-gradient line at the bottom of the address bar that follows the
// real load progress of the active tab, never going back, then fades.

#ifndef ELVIND_TOOLBAR_LOAD_LINE_VIEW_H_
#define ELVIND_TOOLBAR_LOAD_LINE_VIEW_H_

#include "content/public/browser/web_contents_observer.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/linear_animation.h"
#include "ui/views/view.h"

namespace content {
class WebContents;
}  // namespace content

namespace elvind::toolbar {

class LoadLineView : public views::View,
                     public content::WebContentsObserver,
                     public gfx::AnimationDelegate {
  METADATA_HEADER(LoadLineView, views::View)

 public:
  static constexpr int kThickness = 2;

  LoadLineView();
  LoadLineView(const LoadLineView&) = delete;
  LoadLineView& operator=(const LoadLineView&) = delete;
  ~LoadLineView() override;

  // The radius of the bar's rounded ends; the view covers the whole bar.
  void SetCornerRadius(int radius) { corner_radius_ = radius; }

  // Follows the loads of `contents` (the active tab), or none.
  void Watch(content::WebContents* contents);

  // content::WebContentsObserver:
  void DidStartLoading() override;
  void LoadProgressChanged(double progress) override;
  void DidStopLoading() override;
  void WebContentsDestroyed() override;

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override;
  void AnimationEnded(const gfx::Animation* animation) override;

  // views::View:
  void OnPaint(gfx::Canvas* canvas) override;

 private:
  void GoTo(double target);

  double shown_ = 0;
  double from_ = 0;
  double target_ = 0;
  double opacity_ = 1;
  bool stopping_ = false;
  gfx::LinearAnimation move_{this};
  gfx::LinearAnimation fade_{this};
  int corner_radius_ = 0;
};

}  // namespace elvind::toolbar

#endif  // ELVIND_TOOLBAR_LOAD_LINE_VIEW_H_

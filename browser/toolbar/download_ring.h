// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The ring of the download icon (ADR 10, "Cometa, numero nell'icona"): open
// ~70 degrees at the bottom, in the Elio gradient, filled by the average
// progress of the active downloads, never going back when a file is added,
// with a faint sheen that runs from the start of the ring to the fill point,
// pauses and runs again.

#ifndef ELVIND_TOOLBAR_DOWNLOAD_RING_H_
#define ELVIND_TOOLBAR_DOWNLOAD_RING_H_

#include "base/functional/callback.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/linear_animation.h"

namespace gfx {
class Canvas;
class RectF;
}  // namespace gfx

namespace elvind::toolbar {

class DownloadRing : public gfx::AnimationDelegate {
 public:
  explicit DownloadRing(base::RepeatingClosure repaint);
  DownloadRing(const DownloadRing&) = delete;
  DownloadRing& operator=(const DownloadRing&) = delete;
  ~DownloadRing() override;

  // `percentage` of the active downloads, 0 to 100. The ring never goes
  // back while downloads go on.
  void SetProgress(int percentage);
  // No download in progress: the next one starts from empty.
  void Reset();
  // The window is not in use: no sheen until the next progress.
  void Rest();

  void Paint(gfx::Canvas* canvas,
             const gfx::RectF& bounds,
             float stroke,
             SkColor track) const;

 private:
  void PaintRing(gfx::Canvas* canvas,
                 const gfx::RectF& bounds,
                 float stroke,
                 SkColor track) const;

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override;
  void AnimationEnded(const gfx::Animation* animation) override;

  double Fill() const;

  base::RepeatingClosure repaint_;
  double fill_from_ = 0;
  double fill_to_ = 0;
  bool active_ = false;
  bool resting_ = false;
  gfx::LinearAnimation fill_animation_{this};
  gfx::LinearAnimation sheen_animation_{this};
};

}  // namespace elvind::toolbar

#endif  // ELVIND_TOOLBAR_DOWNLOAD_RING_H_

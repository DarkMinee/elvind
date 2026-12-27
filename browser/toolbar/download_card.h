// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The "file scaricato" card (ADR 10, "Cometa, numero nell'icona"): a finished
// download grows out of the download icon as a small card (type, name with
// its full extension, size, "Apri"); further files take its place while it is
// open, counted in a pill on its edge; then it shrinks back into the icon.

#ifndef ELVIND_TOOLBAR_DOWNLOAD_CARD_H_
#define ELVIND_TOOLBAR_DOWNLOAD_CARD_H_

#include <memory>
#include <string>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/scoped_multi_source_observation.h"
#include "base/timer/timer.h"
#include "ui/views/view_tracker.h"
#include "ui/views/widget/widget_observer.h"

namespace views {
class View;
class Widget;
}  // namespace views

namespace elvind {

struct DownloadCardFile {
  std::u16string name;
  // Under the name: "12 MB · Completato".
  std::u16string details;
  // Label and action of the button.
  std::u16string open_label;
  base::RepeatingClosure open;
};

class DownloadCardView;

class DownloadCard : public views::WidgetObserver {
 public:
  // `icon` is the download button.
  explicit DownloadCard(views::View* icon);
  DownloadCard(const DownloadCard&) = delete;
  DownloadCard& operator=(const DownloadCard&) = delete;
  ~DownloadCard() override;

  bool IsOpen() const;

  // Opens the card on `file`, or puts `file` in it if it is open. `count` is
  // the text of the pill ("3 file scaricati"); empty for none.
  void Show(const DownloadCardFile& file, const std::u16string& count);

  // Closes the card: shrinking into the icon, or at once.
  void Close(bool into_icon);

 private:
  // views::WidgetObserver:
  void OnWidgetBoundsChanged(views::Widget* widget,
                             const gfx::Rect& new_bounds) override;
  void OnWidgetDestroying(views::Widget* widget) override;

  void Place();
  void OnTimer();
  void OnOpenPressed(base::RepeatingClosure open);

  views::ViewTracker icon_;
  std::unique_ptr<views::Widget> widget_;
  raw_ptr<views::Widget> window_ = nullptr;
  raw_ptr<DownloadCardView> view_ = nullptr;
  base::OneShotTimer timer_;
  // The icon can still move a little in the toolbar (other buttons come and
  // go): the card stays under it.
  base::RepeatingTimer follow_;
  base::ScopedMultiSourceObservation<views::Widget, views::WidgetObserver>
      observations_{this};
};

}  // namespace elvind

#endif  // ELVIND_TOOLBAR_DOWNLOAD_CARD_H_

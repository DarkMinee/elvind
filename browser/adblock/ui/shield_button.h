// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The shield of the ad blocker, at the right of the toolbar after the
// extensions (ADR 9). Outline only, in a violet-to-peach gradient while
// blocking is on, grey and crossed out while it is off for the site. It can
// show how many items it blocked on the page (off by default) and opens a
// small panel to turn blocking off for the site.

#ifndef ELVIND_ADBLOCK_UI_SHIELD_BUTTON_H_
#define ELVIND_ADBLOCK_UI_SHIELD_BUTTON_H_

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/time/time.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "chrome/browser/ui/views/toolbar/toolbar_button.h"
#include "components/prefs/pref_change_registrar.h"
#include "elvind/adblock/adblock_tab_helper.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/animation/linear_animation.h"
#include "ui/menus/simple_menu_model.h"
#include "ui/views/widget/widget.h"

class BrowserWindowInterface;

namespace gfx {
class ImageSkia;
}

namespace views {
class BubbleDialogDelegate;
}

namespace elvind::adblock {

// The shield drawn at `size` pixels: the gradient outline when blocking is
// `on`, else `off_color` and crossed out.
gfx::ImageSkia CreateShieldImage(int size, bool on, SkColor off_color);

class ShieldButton : public ToolbarButton,
                     public AdblockTabHelper::Observer,
                     public TabStripModelObserver,
                     public ui::SimpleMenuModel::Delegate {
  METADATA_HEADER(ShieldButton, ToolbarButton)

 public:
  explicit ShieldButton(BrowserWindowInterface* browser);
  ShieldButton(const ShieldButton&) = delete;
  ShieldButton& operator=(const ShieldButton&) = delete;
  ~ShieldButton() override;

  // ToolbarButton:
  void UpdateIcon() override;
  void PaintChildren(const views::PaintInfo& paint_info) override;

  // AdblockTabHelper::Observer:
  void OnAdblockStateChanged() override;

  // TabStripModelObserver:
  void OnTabStripModelChanged(
      TabStripModel* tab_strip_model,
      const TabStripModelChange& change,
      const TabStripSelectionChange& selection) override;

  // ui::SimpleMenuModel::Delegate:
  void ExecuteCommand(int command_id, int event_flags) override;

  bool OnMousePressed(const ui::MouseEvent& event) override;
  bool OnMouseDragged(const ui::MouseEvent& event) override;
  void OnMouseReleased(const ui::MouseEvent& event) override;

  // views::AnimationDelegateViews (through ToolbarButton):
  void AnimationProgressed(const gfx::Animation* animation) override;
  void AnimationEnded(const gfx::Animation* animation) override;

 private:
  AdblockTabHelper* GetActiveHelper();
  void ObserveActiveTab();
  void Update();
  void OnPressed();
  void HideFromToolbar();
  void OnBubbleClosed(views::Widget::ClosedReason reason);

  raw_ptr<BrowserWindowInterface> browser_;
  bool blocking_on_ = true;
  int count_ = 0;
  // "Lampo d'elio" (ADR 10): when the page in the active tab has its first
  // blocked item, a ring of light leaves the shield, once per page.
  raw_ptr<const AdblockTabHelper> flash_helper_ = nullptr;
  int flash_count_ = 0;
  gfx::LinearAnimation flash_{this};
  base::ScopedObservation<AdblockTabHelper, AdblockTabHelper::Observer>
      helper_observation_{this};
  PrefChangeRegistrar pref_change_registrar_;
  // The panel; the delegate outlives its widget.
  std::unique_ptr<views::BubbleDialogDelegate> bubble_delegate_;
  std::unique_ptr<views::Widget> bubble_widget_;
  base::TimeTicks bubble_closed_at_;
  // This click closes the panel and does nothing else: the button does not
  // look pressed a second time.
  bool closing_click_ = false;
  base::WeakPtrFactory<ShieldButton> weak_factory_{this};
};

}  // namespace elvind::adblock

#endif  // ELVIND_ADBLOCK_UI_SHIELD_BUTTON_H_

// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Icon and name of the container of the tab, on the right of the address bar
// (ADR 16). A click opens the menu to reopen the page in another one.

#ifndef ELVIND_CONTAINERS_CONTAINER_CHIP_H_
#define ELVIND_CONTAINERS_CONTAINER_CHIP_H_

#include <memory>

#include "base/callback_list.h"
#include "base/memory/weak_ptr.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/menus/simple_menu_model.h"
#include "ui/views/controls/button/label_button.h"

namespace content {
class WebContents;
}

namespace views {
class MenuRunner;
}

namespace elvind::containers {

class ContainerChip : public views::LabelButton {
  METADATA_HEADER(ContainerChip, views::LabelButton)

 public:
  static constexpr int kHeight = 22;

  ContainerChip();
  ContainerChip(const ContainerChip&) = delete;
  ContainerChip& operator=(const ContainerChip&) = delete;
  ~ContainerChip() override;

  // Shows the container of `contents`, or hides if it is in none.
  void Watch(content::WebContents* contents);

  // views::LabelButton:
  void OnThemeChanged() override;

 private:
  void Refresh();
  void ShowMenu();

  base::WeakPtr<content::WebContents> contents_;
  base::CallbackListSubscription changed_subscription_;
  base::CallbackListSubscription synced_subscription_;
  std::unique_ptr<ui::SimpleMenuModel> menu_model_;
  std::unique_ptr<views::MenuRunner> menu_runner_;
};

}  // namespace elvind::containers

#endif  // ELVIND_CONTAINERS_CONTAINER_CHIP_H_

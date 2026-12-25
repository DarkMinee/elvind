// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The list of the containers in the menus: "Reopen in container", "Open link
// in container", "New tab in container" and the new tabs of a group (ADR 16).

#ifndef ELVIND_CONTAINERS_CONTAINER_MENU_MODEL_H_
#define ELVIND_CONTAINERS_CONTAINER_MENU_MODEL_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "ui/menus/simple_menu_model.h"

namespace content {
class BrowserContext;
}

namespace gfx {
struct VectorIcon;
}

namespace elvind::containers {

struct Container;
class ContainerStore;

// For the item that opens the submenu. In a gap of chrome_command_ids.h, below
// the last value Windows accepts; the items follow it.
inline constexpr int kContainerMenuCommandId = 57250;

// Empty for no container.
const gfx::VectorIcon& GetContainerIcon(std::string_view icon);

class ContainerMenuModel : public ui::SimpleMenuModel,
                           public ui::SimpleMenuModel::Delegate {
 public:
  struct Options {
    // Offers "No container".
    bool none = false;
    // Offers a new temporary container.
    bool temporary = true;
    // Left out: the container the tab is in, empty for no container.
    std::optional<std::string> without;
    // Marked as chosen; empty for no container.
    std::optional<std::string> chosen;
    // "Open in Work" instead of "Work".
    bool open_in = false;
    // From GetSite(): offers to always open it in the container `without`.
    std::string site;
  };
  // Gets the id of the container, empty for none.
  using ChosenCallback = base::OnceCallback<void(const std::string&)>;

  ContainerMenuModel(content::BrowserContext* browser_context,
                     const Options& options,
                     ChosenCallback callback);
  ContainerMenuModel(const ContainerMenuModel&) = delete;
  ContainerMenuModel& operator=(const ContainerMenuModel&) = delete;
  ~ContainerMenuModel() override;

  // ui::SimpleMenuModel::Delegate:
  bool IsCommandIdChecked(int command_id) const override;
  void ExecuteCommand(int command_id, int event_flags) override;

 private:
  void Add(const std::string& id,
           std::u16string label,
           const ui::ImageModel& icon,
           bool chosen);

  raw_ptr<content::BrowserContext> browser_context_;
  ChosenCallback callback_;
  // The site and the container of "Always open".
  std::string site_;
  std::string site_container_;
  // Of the items; empty for no container. nullopt is a new temporary one.
  std::vector<std::optional<std::string>> ids_;
};

}  // namespace elvind::containers

#endif  // ELVIND_CONTAINERS_CONTAINER_MENU_MODEL_H_

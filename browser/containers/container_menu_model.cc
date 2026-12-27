// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/containers/container_menu_model.h"

#include <utility>

#include "chrome/grit/generated_resources.h"
#include "components/url_formatter/url_formatter.h"
#include "elvind/containers/container_list.h"
#include "elvind/containers/container_store.h"
#include "elvind/containers/vector_icons.h"
#include "elvind/third_party/lucide/vector_icons.h"
#include "ui/base/accelerators/menu_label_accelerator_util.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_id.h"

namespace elvind::containers {

namespace {

constexpr int kIconSize = 16;

// The containers, no container and the temporary one.
constexpr int kLastCommandId =
    kContainerMenuCommandId + static_cast<int>(kMaxContainers) + 2;
constexpr int kSiteCommandId = kLastCommandId + 1;
// IDC_OTHER_DEVICE_TABS_MENU.
static_assert(kSiteCommandId < 57307);

}  // namespace

const gfx::VectorIcon& GetContainerIcon(std::string_view icon) {
  if (icon.empty()) {
    return kContainerNoneIcon;
  }
  if (icon == "work") {
    return lucide::kBriefcaseIcon;
  }
  if (icon == "bank") {
    return kContainerBankIcon;
  }
  if (icon == "shopping") {
    return lucide::kShoppingCartIcon;
  }
  if (icon == "home") {
    return lucide::kHouseIcon;
  }
  if (icon == "study") {
    return lucide::kGraduationCapIcon;
  }
  if (icon == "music") {
    return lucide::kMusicIcon;
  }
  if (icon == "places") {
    return lucide::kMapPinIcon;
  }
  if (icon == kTemporaryIcon) {
    return kContainerTemporaryIcon;
  }
  return kContainerPersonIcon;
}

ContainerMenuModel::ContainerMenuModel(content::BrowserContext* browser_context,
                                       const Options& options,
                                       ChosenCallback callback)
    : ui::SimpleMenuModel(this),
      browser_context_(browser_context),
      callback_(std::move(callback)) {
  const ContainerStore* const store = ContainerStore::From(browser_context);
  if (!store || !store->enabled()) {
    return;
  }
  const auto add_none = [&] {
    if (options.none && options.without != "") {
      Add(std::string(), l10n_util::GetStringUTF16(IDS_ELVIND_CONTAINER_NONE),
          ui::ImageModel::FromVectorIcon(kContainerNoneIcon, ui::kColorMenuIcon,
                                         kIconSize),
          options.chosen == "");
    }
  };
  // A choice starts with "none", an action ends with it (as in the preview).
  if (options.chosen) {
    add_none();
  }
  for (const Container& container : store->containers()) {
    if (options.without == container.id) {
      continue;
    }
    // More than that only if some were deleted on another device and are still
    // here.
    if (ids_.size() > kMaxContainers) {
      break;
    }
    // In a menu "&" underlines the letter after it.
    const std::u16string name = ui::EscapeMenuLabelAmpersands(container.name);
    Add(container.id,
        options.open_in
            ? l10n_util::GetStringFUTF16(IDS_ELVIND_CONTAINER_OPEN_IN, name)
            : name,
        ui::ImageModel::FromVectorIcon(GetContainerIcon(container.icon),
                                       GetColor(container.color), kIconSize),
        options.chosen == container.id);
  }
  if (options.temporary) {
    AddItemWithIcon(
        kContainerMenuCommandId + 1 + static_cast<int>(ids_.size()),
        l10n_util::GetStringUTF16(IDS_ELVIND_CONTAINER_TEMPORARY),
        ui::ImageModel::FromVectorIcon(GetContainerIcon(kTemporaryIcon),
                                       GetColor(kTemporaryColor), kIconSize));
    ids_.push_back(std::nullopt);
  }
  if (!options.chosen) {
    add_none();
  }
  const Container* const container =
      options.site.empty() ? nullptr
                           : store->Find(options.without.value_or(""));
  if (container) {
    site_ = options.site;
    site_container_ = container->id;
    AddSeparator(ui::NORMAL_SEPARATOR);
    AddCheckItem(
        kSiteCommandId,
        l10n_util::GetStringFUTF16(
            IDS_ELVIND_CONTAINER_ALWAYS, url_formatter::IDNToUnicode(site_),
            ui::EscapeMenuLabelAmpersands(container->name)));
  }
}

ContainerMenuModel::~ContainerMenuModel() = default;

bool ContainerMenuModel::IsCommandIdChecked(int command_id) const {
  const ContainerStore* const store = ContainerStore::From(browser_context_);
  return command_id == kSiteCommandId && store &&
         store->GetContainerForSite(site_) == site_container_;
}

void ContainerMenuModel::ExecuteCommand(int command_id, int event_flags) {
  if (command_id == kSiteCommandId) {
    if (ContainerStore* const store = ContainerStore::From(browser_context_)) {
      store->SetContainerForSite(
          site_, IsCommandIdChecked(command_id) ? "" : site_container_);
    }
    return;
  }
  const size_t index =
      static_cast<size_t>(command_id - kContainerMenuCommandId - 1);
  ContainerStore* const store = ContainerStore::From(browser_context_);
  if (!store || !callback_) {
    return;
  }
  // The callback may close the menu, and with it delete this.
  const std::string id = ids_[index] ? *ids_[index] : store->CreateTemporary();
  std::move(callback_).Run(id);
}

void ContainerMenuModel::Add(const std::string& id,
                             std::u16string label,
                             const ui::ImageModel& icon,
                             bool chosen) {
  AddItemWithIcon(kContainerMenuCommandId + 1 + static_cast<int>(ids_.size()),
                  label, icon);
  if (chosen) {
    SetMinorIcon(
        GetItemCount() - 1,
        ui::ImageModel::FromVectorIcon(
            kContainerCheckIcon, ui::kColorMenuItemForeground, kIconSize));
  }
  ids_.push_back(id);
}

}  // namespace elvind::containers

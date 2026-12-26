// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/containers/containers_handler.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/grit/generated_resources.h"
#include "components/url_formatter/url_formatter.h"
#include "content/public/browser/web_ui.h"
#include "elvind/containers/container_actions.h"
#include "elvind/containers/container_list.h"
#include "elvind/containers/container_store.h"
#include "ui/base/l10n/l10n_util.h"

namespace elvind::containers {

// The handler exists only where there is a store (settings_ui.cc).

ContainersHandler::ContainersHandler(Profile* profile) : profile_(profile) {}

ContainersHandler::~ContainersHandler() = default;

void ContainersHandler::RegisterMessages() {
  const auto add = [this](const std::string& message,
                          void (ContainersHandler::*handle)(
                              const base::ListValue&)) {
    web_ui()->RegisterMessageCallback(
        message, base::BindRepeating(handle, base::Unretained(this)));
  };
  add("getElvindContainers", &ContainersHandler::HandleGet);
  add("setElvindContainersEnabled", &ContainersHandler::HandleSetEnabled);
  add("setElvindContainersClear", &ContainersHandler::HandleSetClear);
  add("addElvindContainer", &ContainersHandler::HandleAdd);
  add("setElvindContainerName", &ContainersHandler::HandleSetName);
  add("setElvindContainerColor", &ContainersHandler::HandleSetColor);
  add("setElvindContainerIcon", &ContainersHandler::HandleSetIcon);
  add("emptyElvindContainer", &ContainersHandler::HandleEmpty);
  add("deleteElvindContainer", &ContainersHandler::HandleDelete);
  add("removeElvindContainerSite", &ContainersHandler::HandleRemoveSite);
  add("keepElvindContainer", &ContainersHandler::HandleKeep);
}

void ContainersHandler::OnJavascriptAllowed() {
  ContainerStore* const store = ContainerStore::From(profile_);
  changed_subscription_ = store->RegisterOnChanged(base::BindRepeating(
      &ContainersHandler::PushState, base::Unretained(this)));
  tabs_subscription_ = store->RegisterOnTabsChanged(base::BindRepeating(
      &ContainersHandler::PushState, base::Unretained(this)));
}

void ContainersHandler::OnJavascriptDisallowed() {
  changed_subscription_ = {};
  tabs_subscription_ = {};
  weak_factory_.InvalidateWeakPtrs();
}

void ContainersHandler::HandleGet(const base::ListValue& args) {
  AllowJavascript();
  ResolveJavascriptCallback(args[0], GetState());
}

void ContainersHandler::HandleSetEnabled(const base::ListValue& args) {
  if (args[0].GetBool()) {
    TurnOn(profile_);
  } else {
    TurnOff(profile_);
  }
}

void ContainersHandler::HandleSetClear(const base::ListValue& args) {
  ContainerStore::From(profile_)->SetClearWithBrowsingData(args[0].GetBool());
}

void ContainersHandler::HandleAdd(const base::ListValue& args) {
  AllowJavascript();
  ContainerStore* const store = ContainerStore::From(profile_);
  const std::string id = store->Add();
  const Container* const container = store->Find(id);
  ResolveJavascriptCallback(
      args[0], base::DictValue().Set("id", id).Set(
                   "name", container ? container->name : std::u16string()));
}

void ContainersHandler::HandleSetName(const base::ListValue& args) {
  ContainerStore::From(profile_)->SetName(
      args[0].GetString(), base::UTF8ToUTF16(args[1].GetString()));
}

void ContainersHandler::HandleSetColor(const base::ListValue& args) {
  ContainerStore::From(profile_)->SetColor(args[0].GetString(),
                                           args[1].GetString());
}

void ContainersHandler::HandleSetIcon(const base::ListValue& args) {
  ContainerStore::From(profile_)->SetIcon(args[0].GetString(),
                                          args[1].GetString());
}

void ContainersHandler::HandleEmpty(const base::ListValue& args) {
  AllowJavascript();
  const std::string& id = args[1].GetString();
  // The tabs load again also if the page is gone by then.
  ContainerStore::From(profile_)->Empty(
      id, base::BindOnce(
              [](base::WeakPtr<Profile> profile, const std::string& id) {
                if (profile) {
                  ReloadTabs(profile.get(), id);
                }
              },
              profile_->GetWeakPtr(), id)
              .Then(base::BindOnce(&ContainersHandler::OnEmptied,
                                   weak_factory_.GetWeakPtr(),
                                   args[0].GetString())));
}

void ContainersHandler::OnEmptied(const std::string& callback_id) {
  ResolveJavascriptCallback(base::Value(callback_id), base::Value());
}

void ContainersHandler::HandleDelete(const base::ListValue& args) {
  DeleteContainer(profile_, args[0].GetString());
}

void ContainersHandler::HandleRemoveSite(const base::ListValue& args) {
  ContainerStore::From(profile_)->SetContainerForSite(args[0].GetString(), "");
}

void ContainersHandler::HandleKeep(const base::ListValue& args) {
  ContainerStore::From(profile_)->Keep(args[0].GetString());
}

base::DictValue ContainersHandler::GetState() const {
  const ContainerStore* const store = ContainerStore::From(profile_);
  base::ListValue containers;
  for (const Container& container : store->containers()) {
    const int tabs = store->GetTabs(container.id).size();
    containers.Append(
        base::DictValue()
            .Set("id", container.id)
            .Set("name", container.name)
            .Set("color", container.color)
            .Set("icon", container.icon)
            .Set("removedElsewhere", container.removed_elsewhere)
            .Set("tabsLabel", l10n_util::GetPluralStringFUTF16(
                                  IDS_ELVIND_CONTAINER_SETTINGS_TABS, tabs))
            .Set("deleteLabel",
                 l10n_util::GetPluralStringFUTF16(
                     IDS_ELVIND_CONTAINER_SETTINGS_DELETE_CONFIRM, tabs)));
  }
  base::ListValue sites;
  for (const auto& [site, id] : store->site_rules()) {
    if (const Container* const container = store->Find(id)) {
      sites.Append(base::DictValue()
                       .Set("site", site)
                       .Set("label", url_formatter::IDNToUnicode(site))
                       .Set("name", container->name)
                       .Set("color", container->color));
    }
  }
  base::ListValue colors;
  for (const std::string_view color : GetColorIds()) {
    colors.Append(base::DictValue().Set("id", color).Set(
        "value", base::StringPrintf("#%06x", GetColor(color) & 0xffffff)));
  }
  base::ListValue icons;
  for (const std::string_view icon : GetIconIds()) {
    icons.Append(icon);
  }
  const int tabs = store->GetAllTabs().size();
  return base::DictValue()
      .Set("enabled", store->enabled())
      .Set("clear", store->clear_with_browsing_data())
      .Set("full", store->containers().size() >= kMaxContainers)
      .Set("tabs", tabs)
      .Set("offLabel", l10n_util::GetPluralStringFUTF16(
                           IDS_ELVIND_CONTAINER_SETTINGS_OFF_CONFIRM, tabs))
      .Set("containers", std::move(containers))
      .Set("sites", std::move(sites))
      .Set("colors", std::move(colors))
      .Set("icons", std::move(icons));
}

void ContainersHandler::PushState() {
  FireWebUIListener("elvind-containers-changed", GetState());
}

}  // namespace elvind::containers

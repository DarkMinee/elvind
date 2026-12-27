// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Settings > Containers (ADR 16): the switch, the list and what can be done
// with each container.

#ifndef ELVIND_CONTAINERS_CONTAINERS_HANDLER_H_
#define ELVIND_CONTAINERS_CONTAINERS_HANDLER_H_

#include <string>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "chrome/browser/ui/webui/settings/settings_page_ui_handler.h"

class Profile;

namespace elvind::containers {

class ContainersHandler : public settings::SettingsPageUIHandler {
 public:
  explicit ContainersHandler(Profile* profile);
  ContainersHandler(const ContainersHandler&) = delete;
  ContainersHandler& operator=(const ContainersHandler&) = delete;
  ~ContainersHandler() override;

  // settings::SettingsPageUIHandler:
  void RegisterMessages() override;
  void OnJavascriptAllowed() override;
  void OnJavascriptDisallowed() override;

 private:
  void HandleGet(const base::ListValue& args);
  void HandleSetEnabled(const base::ListValue& args);
  void HandleSetClear(const base::ListValue& args);
  void HandleAdd(const base::ListValue& args);
  void HandleSetName(const base::ListValue& args);
  void HandleSetColor(const base::ListValue& args);
  void HandleSetIcon(const base::ListValue& args);
  void HandleEmpty(const base::ListValue& args);
  void HandleDelete(const base::ListValue& args);
  void HandleRemoveSite(const base::ListValue& args);
  void HandleKeep(const base::ListValue& args);

  void OnEmptied(const std::string& callback_id);
  base::DictValue GetState() const;
  void PushState();

  const raw_ptr<Profile> profile_;
  base::CallbackListSubscription changed_subscription_;
  base::CallbackListSubscription tabs_subscription_;
  base::WeakPtrFactory<ContainersHandler> weak_factory_{this};
};

}  // namespace elvind::containers

#endif  // ELVIND_CONTAINERS_CONTAINERS_HANDLER_H_

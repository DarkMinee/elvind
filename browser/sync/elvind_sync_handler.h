// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Settings > You and Elvind > Sync (ADR 7): create or join a sync chain with
// the 24-word code, see its devices, choose what syncs, leave the chain.

#ifndef ELVIND_SYNC_ELVIND_SYNC_HANDLER_H_
#define ELVIND_SYNC_ELVIND_SYNC_HANDLER_H_

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/values.h"
#include "chrome/browser/ui/webui/settings/settings_page_ui_handler.h"
#include "components/sync/service/sync_service_observer.h"
#include "components/sync_device_info/device_info_tracker.h"

class Profile;

namespace network {
class SimpleURLLoader;
}

namespace syncer {
class SyncService;
}

namespace elvind::sync {

class ElvindSyncHandler : public settings::SettingsPageUIHandler,
                          public syncer::SyncServiceObserver,
                          public syncer::DeviceInfoTracker::Observer {
 public:
  explicit ElvindSyncHandler(Profile* profile);
  ElvindSyncHandler(const ElvindSyncHandler&) = delete;
  ElvindSyncHandler& operator=(const ElvindSyncHandler&) = delete;
  ~ElvindSyncHandler() override;

  // settings::SettingsPageUIHandler:
  void RegisterMessages() override;
  void OnJavascriptAllowed() override;
  void OnJavascriptDisallowed() override;

  // syncer::SyncServiceObserver:
  void OnStateChanged(syncer::SyncService* sync) override;
  void OnSyncShutdown(syncer::SyncService* sync) override;

  // syncer::DeviceInfoTracker::Observer:
  void OnDeviceInfoChange() override;

 private:
  void HandleGetStatus(const base::ListValue& args);
  void HandleNewCode(const base::ListValue& args);
  void HandleGetCode(const base::ListValue& args);
  void HandleJoin(const base::ListValue& args);
  void HandleSetType(const base::ListValue& args);
  void HandleLeave(const base::ListValue& args);
  // Asks the sync server whether today's usage is past 80% of the free
  // plan (GET <sync url>/status, public). The page then shows a discreet
  // "servers are busy" notice. Resolves false on any error.
  void HandleGetServerBusy(const base::ListValue& args);
  void OnServerStatus(std::optional<std::string> body);

  base::DictValue GetStatus() const;
  void PushStatus();
  syncer::SyncService* sync_service() const;
  syncer::DeviceInfoTracker* device_tracker() const;

  const raw_ptr<Profile> profile_;
  base::ScopedObservation<syncer::SyncService, syncer::SyncServiceObserver>
      sync_observation_{this};
  base::ScopedObservation<syncer::DeviceInfoTracker,
                          syncer::DeviceInfoTracker::Observer>
      device_observation_{this};
  std::unique_ptr<network::SimpleURLLoader> status_loader_;
  std::vector<base::Value> busy_callbacks_;
  base::WeakPtrFactory<ElvindSyncHandler> weak_factory_{this};
};

}  // namespace elvind::sync

#endif  // ELVIND_SYNC_ELVIND_SYNC_HANDLER_H_

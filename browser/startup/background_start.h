// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef ELVIND_STARTUP_BACKGROUND_START_H_
#define ELVIND_STARTUP_BACKGROUND_START_H_

#include <memory>

#include "base/callback_list.h"
#include "base/files/file_path.h"
#include "base/no_destructor.h"
#include "base/scoped_observation.h"
#include "chrome/browser/profiles/profile_attributes_storage.h"
#include "chrome/browser/startup/startup_launch_manager.h"
#include "chrome/browser/ui/browser_window/public/browser_collection_observer.h"
#include "components/prefs/pref_member.h"

class BrowserWindowInterface;
class GlobalBrowserCollection;
class PrefRegistrySimple;
class ScopedKeepAlive;
class ScopedProfileKeepAlive;

namespace elvind::startup {

void RegisterLocalStatePrefs(PrefRegistrySimple* registry);

// "Start Elvind with Windows" in Settings > System (ADR 15). While it is on,
// Windows starts Elvind at login without a window, and Elvind stays in memory
// with the last used profile when its windows close, so that the next window
// opens at once. Exit in the menu still closes everything.
class BackgroundStart : public BrowserCollectionObserver,
                        public ProfileAttributesStorage::Observer {
 public:
  static BackgroundStart* Get();

  BackgroundStart(const BackgroundStart&) = delete;
  BackgroundStart& operator=(const BackgroundStart&) = delete;

  // Called once, before the first window opens and before
  // StartupLaunchManager writes to the registry.
  void Start();

  // Called by Exit in the menu, before it closes the windows: lets the process
  // end with the last of them. Should a page keep its window open, Elvind
  // stays in memory again from the next window on.
  void Suspend();

  // BrowserCollectionObserver:
  void OnBrowserCreated(BrowserWindowInterface* browser) override;

  // ProfileAttributesStorage::Observer:
  void OnProfileWillBeRemoved(const base::FilePath& profile_path) override;

 private:
  friend class base::NoDestructor<BackgroundStart>;

  BackgroundStart();
  ~BackgroundStart() override;

  void OnPrefChanged();
  void UpdateKeepAlive();
  void HoldProfileOf(BrowserWindowInterface* browser);
  void OnAppTerminating();

  BooleanPrefMember enabled_;

  // False until a window opens, unless Elvind was started without one on
  // purpose: a launch that only does a job and quits must still quit.
  bool may_stay_alive_ = false;

  std::unique_ptr<ScopedKeepAlive> keep_alive_;
  std::unique_ptr<ScopedProfileKeepAlive> profile_keep_alive_;

  StartupLaunchManager::Client launch_client_{StartupLaunchReason::kElvind};

  base::ScopedObservation<GlobalBrowserCollection, BrowserCollectionObserver>
      browsers_{this};
  base::ScopedObservation<ProfileAttributesStorage,
                          ProfileAttributesStorage::Observer>
      profiles_{this};
  base::CallbackListSubscription terminating_;
};

}  // namespace elvind::startup

#endif  // ELVIND_STARTUP_BACKGROUND_START_H_

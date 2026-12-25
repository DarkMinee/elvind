// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/startup/background_start.h"

#include "base/command_line.h"
#include "base/functional/bind.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/lifetime/termination_notification.h"
#include "chrome/browser/profiles/keep_alive/profile_keep_alive_types.h"
#include "chrome/browser/profiles/keep_alive/scoped_profile_keep_alive.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/global_browser_collection.h"
#include "chrome/common/chrome_switches.h"
#include "components/keep_alive_registry/keep_alive_registry.h"
#include "components/keep_alive_registry/keep_alive_types.h"
#include "components/keep_alive_registry/scoped_keep_alive.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "elvind/startup/background_start_prefs.h"

namespace elvind::startup {

void RegisterLocalStatePrefs(PrefRegistrySimple* registry) {
  registry->RegisterBooleanPref(kStartWithWindowsPref, false);
}

// static
BackgroundStart* BackgroundStart::Get() {
  static base::NoDestructor<BackgroundStart> background_start;
  return background_start.get();
}

BackgroundStart::BackgroundStart() = default;
BackgroundStart::~BackgroundStart() = default;

void BackgroundStart::Start() {
  may_stay_alive_ = base::CommandLine::ForCurrentProcess()->HasSwitch(
      switches::kNoStartupWindow);
  // This object is never destroyed, so everything it holds or observes is let
  // go here.
  terminating_ = browser_shutdown::AddAppTerminatingCallback(base::BindOnce(
      &BackgroundStart::OnAppTerminating, base::Unretained(this)));
  browsers_.Observe(GlobalBrowserCollection::GetInstance());
  profiles_.Observe(
      &g_browser_process->profile_manager()->GetProfileAttributesStorage());
  enabled_.Init(kStartWithWindowsPref, g_browser_process->local_state(),
                base::BindRepeating(&BackgroundStart::OnPrefChanged,
                                    base::Unretained(this)));
  OnPrefChanged();
}

void BackgroundStart::Suspend() {
  profile_keep_alive_.reset();
  keep_alive_.reset();
}

void BackgroundStart::OnBrowserCreated(BrowserWindowInterface* browser) {
  may_stay_alive_ = true;
  UpdateKeepAlive();
  HoldProfileOf(browser);
}

void BackgroundStart::OnProfileWillBeRemoved(
    const base::FilePath& profile_path) {
  // A profile is deleted only once nothing holds it.
  if (profile_keep_alive_ && profile_keep_alive_->profile() &&
      profile_keep_alive_->profile()->GetPath() == profile_path) {
    profile_keep_alive_.reset();
  }
}

void BackgroundStart::OnPrefChanged() {
  launch_client_.SetLaunchOnStartup(enabled_.GetValue());
  UpdateKeepAlive();
  if (enabled_.GetValue()) {
    // Just turned on in Settings: hold the profile of the window in use.
    GlobalBrowserCollection::GetInstance()->ForEach(
        [this](BrowserWindowInterface* browser) {
          HoldProfileOf(browser);
          return !profile_keep_alive_;
        },
        BrowserCollection::Order::kActivation);
  }
}

void BackgroundStart::UpdateKeepAlive() {
  if (!enabled_.GetValue()) {
    Suspend();
    return;
  }
  if (!may_stay_alive_ || keep_alive_ ||
      KeepAliveRegistry::GetInstance()->IsShuttingDown()) {
    return;
  }
  // Restart allowed: Chromium restarts a browser without windows by itself
  // when an update is waiting.
  keep_alive_ =
      std::make_unique<ScopedKeepAlive>(KeepAliveOrigin::BACKGROUND_MODE_MANAGER,
                                        KeepAliveRestartOption::ENABLED);
}

void BackgroundStart::HoldProfileOf(BrowserWindowInterface* browser) {
  if (!keep_alive_) {
    return;
  }
  Profile* const profile = browser->GetProfile()->GetOriginalProfile();
  if (!profile->IsRegularProfile() ||
      (profile_keep_alive_ && profile_keep_alive_->profile() == profile)) {
    return;
  }
  profile_keep_alive_ = ScopedProfileKeepAlive::TryAcquire(
      profile, ProfileKeepAliveOrigin::kBackgroundMode);
}

void BackgroundStart::OnAppTerminating() {
  enabled_.Destroy();
  browsers_.Reset();
  profiles_.Reset();
  Suspend();
}

}  // namespace elvind::startup

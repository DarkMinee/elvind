// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef ELVIND_UPDATER_UPDATER_H_
#define ELVIND_UPDATER_UPDATER_H_

#include <memory>
#include <optional>
#include <string>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/sequence_checker.h"
#include "base/timer/timer.h"
#include "base/version.h"

class PrefRegistrySimple;

namespace network {
class SimpleURLLoader;
}

namespace elvind::updater {

// Local State: automatic updates on (default) or off, and when Elvind last
// asked GitHub for a new version.
inline constexpr char kEnabledPref[] = "elvind.updater.enabled";
inline constexpr char kLastCheckPref[] = "elvind.updater.last_check";

void RegisterLocalStatePrefs(PrefRegistrySimple* registry);

// Keeps an installed Elvind up to date from the project's GitHub Releases
// (ADR 13). Once a day it reads the list of releases; when one has a higher
// version it downloads its installer, checks it against the SHA-256 published
// next to it, and runs it. The installer puts the new version next to the
// one in use, which Elvind swaps in at the next restart; the menu then
// offers to restart. Only the request for the list and the downloads leave
// the computer: no cookies, nothing about the user.
class Updater {
 public:
  enum class State {
    kIdle,
    kChecking,
    kDownloading,
    kInstalling,
    kInstalled,  // A newer version waits for a restart.
    kUpToDate,
    kFailed,
    kNotInstalled,  // A build run from its build folder: nothing to update.
  };

  struct Status {
    State state = State::kIdle;
    int progress = 0;  // 0-100 while downloading.
    std::string version;  // The new version, once known.
  };

  using Observer = base::RepeatingCallback<void(const Status&)>;

  static Updater* Get();

  Updater(const Updater&) = delete;
  Updater& operator=(const Updater&) = delete;

  // A minute after start, then every hour: checks if automatic updates are
  // on and the last check is more than a day old.
  void StartAutomaticChecks();

  // Checks now (Settings > About Elvind), and reports every change of state
  // to `observer` until another observer takes its place.
  void CheckNow(Observer observer);

 private:
  friend class base::NoDestructor<Updater>;

  struct Release {
    base::Version version;
    std::string installer_url;
    std::string checksum_url;
  };

  Updater();
  ~Updater();

  void MaybeCheckAutomatically();
  void Check();
  void SetState(State state, int progress = 0);
  void OnReleasesDownloaded(std::optional<std::string> body);
  void OnChecksumDownloaded(std::optional<std::string> body);
  void OnDownloadProgress(uint64_t current);
  void OnInstallerDownloaded(base::FilePath path);
  void OnInstallerVerified(bool ok);
  void OnInstallerFinished(bool ok);

  Status status_;
  Observer observer_;
  bool busy_ = false;
  Release release_;
  std::string expected_sha256_;
  int64_t installer_size_ = 0;
  base::FilePath installer_;
  std::unique_ptr<network::SimpleURLLoader> loader_;
  base::RepeatingTimer timer_;
  SEQUENCE_CHECKER(sequence_checker_);
  base::WeakPtrFactory<Updater> weak_factory_{this};
};

}  // namespace elvind::updater

#endif  // ELVIND_UPDATER_UPDATER_H_

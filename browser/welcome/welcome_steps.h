// Copyright The Elvind Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// The first run of Elvind (ADR 14): the steps the new tab page shows the first
// time, over its background. What each step changes in the browser: theme,
// new tab background, search engine, shield, data imported from another
// browser, password manager extensions, default browser. Owned by the new tab page handler.

#ifndef ELVIND_WELCOME_WELCOME_STEPS_H_
#define ELVIND_WELCOME_WELCOME_STEPS_H_

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "chrome/browser/importer/importer_progress_observer.h"  // nogncheck

class ExternalProcessImporterHost;
class ImporterList;
class Profile;

namespace content {
class WebContents;
}  // namespace content

namespace elvind::welcome {

struct Browser {
  int index = 0;
  std::string name;
  std::string profile;
  bool favorites = false;
  bool passwords = false;
  bool history = false;
  bool autofill = false;
};

struct Engine {
  int64_t id = 0;
  std::string name;
  bool is_default = false;
};

class WelcomeSteps : public importer::ImporterProgressObserver {
 public:
  explicit WelcomeSteps(Profile* profile);
  WelcomeSteps(const WelcomeSteps&) = delete;
  WelcomeSteps& operator=(const WelcomeSteps&) = delete;
  ~WelcomeSteps() override;

  // The search engines the user can choose, the default first.
  std::vector<Engine> GetEngines() const;
  // 0 follows the system, 1 light, 2 dark (ThemeService::BrowserColorScheme).
  int GetColorScheme() const;
  bool IsAggressiveBlocking() const;
  // Whether the containers (ADR 16) are there but off.
  bool CanTurnOnContainers() const;

  // The browsers found on this computer, then `callback`.
  void GetBrowsers(base::OnceCallback<void(std::vector<Browser>)> callback);
  // Imports from the browser at `index` of GetBrowsers(), then `callback`
  // with whether something was imported.
  void Import(int index,
              bool favorites,
              bool passwords,
              bool history,
              bool autofill,
              base::OnceCallback<void(bool)> callback);

  void SetColorScheme(int scheme);
  void SetNewTabLook(int background, int variant);
  void SetSearchEngine(int64_t id);
  void SetAggressiveBlocking(bool aggressive);
  // On Windows 10 and later this opens the Windows settings, where the user
  // picks Elvind.
  void SetAsDefaultBrowser();
  void TurnOnContainers();
  // Installs the password manager extensions `ids` from the Chrome Web Store,
  // one after the other, each after the usual confirmation, without the
  // bubble that follows. Only the extensions offered by the first run are
  // installed. With `stop_saving`, once at least one is installed, Elvind
  // stops offering to save passwords (they stay filled in). Goes on if the
  // page closes.
  void InstallPasswordManagers(content::WebContents* web_contents,
                               const std::vector<std::string>& ids,
                               bool stop_saving);
  // The first run is over: elvind::ntp::kWelcomeDonePref.
  void Finish();

 private:
  void OnBrowsersDetected(
      base::OnceCallback<void(std::vector<Browser>)> callback);

  // Data really reached the profile (not only an item that ended).
  void OnSomethingImported();

  // importer::ImporterProgressObserver:
  void ImportStarted() override;
  void ImportItemStarted(user_data_importer::ImportItem item) override;
  void ImportItemEnded(user_data_importer::ImportItem item) override;
  void ImportEnded() override;

  raw_ptr<Profile> profile_;
  std::unique_ptr<ImporterList> importer_list_;
  // Deletes itself when the import ends.
  raw_ptr<ExternalProcessImporterHost> importer_host_ = nullptr;
  bool imported_something_ = false;
  base::OnceCallback<void(bool)> import_callback_;
  base::WeakPtrFactory<WelcomeSteps> weak_factory_{this};
};

}  // namespace elvind::welcome

#endif  // ELVIND_WELCOME_WELCOME_STEPS_H_

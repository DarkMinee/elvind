// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Settings > About Elvind on Windows: shows what the Elvind updater is doing
// (checking, downloading with its percentage, ready to restart, up to date).

#include <memory>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "chrome/browser/ui/webui/help/version_updater.h"
#include "chrome/grit/generated_resources.h"
#include "ui/base/l10n/l10n_util.h"
#include "elvind/updater/updater.h"

namespace {

class VersionUpdaterElvind : public VersionUpdater {
 public:
  VersionUpdaterElvind() = default;
  ~VersionUpdaterElvind() override = default;

  void CheckForUpdate(StatusCallback status_callback,
                      PromoteCallback promote_callback) override {
    status_callback_ = std::move(status_callback);
    elvind::updater::Updater::Get()->CheckNow(base::BindRepeating(
        &VersionUpdaterElvind::OnStatus, weak_factory_.GetWeakPtr()));
  }

 private:
  void OnStatus(const elvind::updater::Updater::Status& status) {
    using State = elvind::updater::Updater::State;
    Status out = UPDATED;
    int progress = 0;
    switch (status.state) {
      case State::kIdle:
      case State::kChecking:
        out = CHECKING;
        break;
      case State::kDownloading:
      case State::kInstalling:
        out = UPDATING;
        progress = status.progress;
        break;
      case State::kInstalled:
        out = NEARLY_UPDATED;
        break;
      case State::kUpToDate:
        out = UPDATED;
        break;
      case State::kFailed:
        out = FAILED;
        break;
      case State::kNotInstalled:
        out = DISABLED;  // Hides the update line: nothing to update here.
        break;
    }
    status_callback_.Run(
        out, progress, false, false, status.version, 0,
        out == FAILED
            ? l10n_util::GetStringUTF16(IDS_SETTINGS_ELVIND_UPDATE_FAILED)
            : std::u16string());
  }

  StatusCallback status_callback_;
  base::WeakPtrFactory<VersionUpdaterElvind> weak_factory_{this};
};

}  // namespace

std::unique_ptr<VersionUpdater> VersionUpdater::Create(
    content::WebContents* web_contents) {
  return std::make_unique<VersionUpdaterElvind>();
}

// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/updater/updater.h"

#include <array>
#include <optional>
#include <utility>

#include "base/base_paths.h"
#include "base/command_line.h"
#include "base/files/file.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/path_service.h"
#include "base/process/launch.h"
#include "base/process/process.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "base/values.h"
#include "base/win/registry.h"
#include "chrome/browser/browser_process.h"
#include "chrome/install_static/install_util.h"
#include "chrome/installer/util/install_util.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "components/version_info/version_info.h"
#include "crypto/hash.h"
#include "net/base/load_flags.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "url/gurl.h"

namespace elvind::updater {

namespace {

constexpr char kReleasesUrl[] =
    "https://api.github.com/repos/DarkMinee/elvind/releases?per_page=10";
constexpr char kInstallerSuffix[] = "_installer.exe";
constexpr char kChecksumSuffix[] = ".sha256";

constexpr base::TimeDelta kCheckInterval = base::Days(1);
constexpr base::TimeDelta kFirstCheckDelay = base::Minutes(1);
constexpr base::TimeDelta kTimerPeriod = base::Hours(1);
constexpr base::TimeDelta kInstallTimeout = base::Minutes(10);
constexpr size_t kMaxListSize = 1024 * 1024;
constexpr int64_t kMaxInstallerSize = 512 * 1024 * 1024;

// Exit codes of setup.exe (chrome/installer/util/util_constants.h) that mean
// the new version is in place.
constexpr int kFirstInstallSuccess = 0;
constexpr int kNewVersionUpdated = 2;
constexpr int kInUseUpdated = 30;

constexpr net::NetworkTrafficAnnotationTag kTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("elvind_updater", R"(
        semantics {
          sender: "Elvind updater"
          description:
            "Reads the list of Elvind releases published on GitHub and, when "
            "there is a newer version, downloads its installer and the "
            "SHA-256 checksum published with it."
          trigger: "A minute after start and then once a day, or when the "
            "user opens Settings > About Elvind."
          data: "None: plain requests for public files."
          destination: OTHER
        }
        policy {
          cookies_allowed: NO
          setting: "Settings > About Elvind > Update Elvind automatically."
          policy_exception_justification: "Not implemented."
        })");

enum class InstallKind { kNone, kUser, kAllUsers };

// Whether this chrome.exe is an installed copy, for this user or for
// everyone, or a build run from its build folder.
InstallKind GetInstallKind() {
  base::FilePath exe_dir;
  if (!base::PathService::Get(base::DIR_EXE, &exe_dir)) {
    return InstallKind::kNone;
  }
  const auto is_under = [&exe_dir](int key) {
    base::FilePath root;
    return base::PathService::Get(key, &root) &&
           base::FilePath::CompareEqualIgnoreCase(
               exe_dir.value(),
               root.Append(install_static::GetChromeInstallSubDirectory())
                   .Append(FILE_PATH_LITERAL("Application"))
                   .value());
  };
  if (is_under(base::DIR_LOCAL_APP_DATA)) {
    return InstallKind::kUser;
  }
  if (is_under(base::DIR_PROGRAM_FILES)) {
    return InstallKind::kAllUsers;
  }
  // Installed for this user in a folder of their choice.
  std::wstring location;
  base::win::RegKey key;
  if (key.Open(HKEY_CURRENT_USER,
               install_static::GetUninstallRegistryPath().c_str(),
               KEY_QUERY_VALUE | KEY_WOW64_32KEY) == ERROR_SUCCESS &&
      key.ReadValue(L"InstallLocation", &location) == ERROR_SUCCESS &&
      !location.empty() &&
      base::FilePath::CompareEqualIgnoreCase(
          exe_dir.value(),
          base::FilePath(location).StripTrailingSeparators().value())) {
    return InstallKind::kUser;
  }
  return InstallKind::kNone;
}

bool IsInstalledCopy() {
  return GetInstallKind() != InstallKind::kNone;
}

std::unique_ptr<network::SimpleURLLoader> MakeLoader(const std::string& url) {
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(url);
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->load_flags = net::LOAD_DISABLE_CACHE;
  request->headers.SetHeader("User-Agent", "Elvind");
  auto loader = network::SimpleURLLoader::Create(std::move(request),
                                                 kTrafficAnnotation);
  loader->SetRetryOptions(
      2, network::SimpleURLLoader::RETRY_ON_NETWORK_CHANGE |
             network::SimpleURLLoader::RETRY_ON_5XX);
  return loader;
}

bool CheckSha256(const base::FilePath& file, const std::string& expected) {
  base::File in(file, base::File::FLAG_OPEN | base::File::FLAG_READ);
  if (!in.IsValid()) {
    return false;
  }
  crypto::hash::Hasher hasher(crypto::hash::HashKind::kSha256);
  std::array<uint8_t, 64 * 1024> buffer;
  while (true) {
    std::optional<size_t> read = in.ReadAtCurrentPos(buffer);
    if (!read) {
      return false;
    }
    if (*read == 0) {
      break;
    }
    hasher.Update(base::span(buffer).first(*read));
  }
  std::array<uint8_t, crypto::hash::kSha256Size> digest;
  hasher.Finish(digest);
  return base::HexEncodeLower(digest) == expected;
}

// Moves the downloaded file to a folder of its own with an .exe name, checks
// its SHA-256, and returns the new path, empty if anything fails.
base::FilePath PrepareInstaller(base::FilePath downloaded,
                                std::string expected_sha256) {
  base::FilePath dir;
  if (!base::CreateNewTempDirectory(FILE_PATH_LITERAL("elvind_update"),
                                    &dir)) {
    base::DeleteFile(downloaded);
    return {};
  }
  const base::FilePath installer =
      dir.Append(FILE_PATH_LITERAL("elvind_installer.exe"));
  if (!base::Move(downloaded, installer) ||
      !CheckSha256(installer, expected_sha256)) {
    base::DeletePathRecursively(dir);
    return {};
  }
  return installer;
}

// Runs the installer: it installs the new version next to the one in use
// and does not start it. For an Elvind installed for everyone, Windows asks
// for administrator rights.
bool RunInstaller(base::FilePath installer) {
  base::CommandLine command(installer);
  command.AppendSwitch("do-not-launch-chrome");
  base::LaunchOptions options;
  options.start_hidden = true;
  if (GetInstallKind() == InstallKind::kAllUsers) {
    command.AppendSwitch("system-level");
    options.elevated = true;
  }
  base::Process process = base::LaunchProcess(command, options);
  int exit_code = -1;
  const bool finished =
      process.IsValid() &&
      process.WaitForExitWithTimeout(kInstallTimeout, &exit_code);
  base::DeletePathRecursively(installer.DirName());
  return finished &&
         (exit_code == kFirstInstallSuccess || exit_code == kNewVersionUpdated ||
          exit_code == kInUseUpdated);
}

}  // namespace

void RegisterLocalStatePrefs(PrefRegistrySimple* registry) {
  registry->RegisterBooleanPref(kEnabledPref, true);
  registry->RegisterTimePref(kLastCheckPref, base::Time());
}

// static
Updater* Updater::Get() {
  static base::NoDestructor<Updater> updater;
  return updater.get();
}

Updater::Updater() = default;
Updater::~Updater() = default;

void Updater::StartAutomaticChecks() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (!IsInstalledCopy() || timer_.IsRunning()) {
    return;
  }
  timer_.Start(FROM_HERE, kTimerPeriod,
               base::BindRepeating(&Updater::MaybeCheckAutomatically,
                                   base::Unretained(this)));
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(&Updater::MaybeCheckAutomatically,
                     weak_factory_.GetWeakPtr()),
      kFirstCheckDelay);
}

void Updater::MaybeCheckAutomatically() {
  PrefService* local_state = g_browser_process->local_state();
  if (!local_state || !local_state->GetBoolean(kEnabledPref) ||
      status_.state == State::kInstalled) {
    return;
  }
  if (base::Time::Now() - local_state->GetTime(kLastCheckPref) <
      kCheckInterval) {
    return;
  }
  Check();
}

void Updater::CheckNow(Observer observer) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  observer_ = std::move(observer);
  if (!IsInstalledCopy()) {
    SetState(State::kNotInstalled);
    return;
  }
  if (busy_ || status_.state == State::kInstalled) {
    observer_.Run(status_);  // Already under way, or done.
    return;
  }
  Check();
}

void Updater::Check() {
  if (busy_ || !g_browser_process->shared_url_loader_factory()) {
    return;
  }
  busy_ = true;
  g_browser_process->local_state()->SetTime(kLastCheckPref, base::Time::Now());
  status_.version.clear();
  SetState(State::kChecking);
  loader_ = MakeLoader(kReleasesUrl);
  loader_->DownloadToString(
      g_browser_process->shared_url_loader_factory().get(),
      base::BindOnce(&Updater::OnReleasesDownloaded,
                     weak_factory_.GetWeakPtr()),
      kMaxListSize);
}

void Updater::SetState(State state, int progress) {
  status_.state = state;
  status_.progress = progress;
  if (state == State::kUpToDate || state == State::kFailed ||
      state == State::kInstalled || state == State::kNotInstalled) {
    busy_ = false;
    loader_.reset();
  }
  if (observer_) {
    observer_.Run(status_);
  }
}

void Updater::OnReleasesDownloaded(std::optional<std::string> body) {
  if (!body) {
    SetState(State::kFailed);
    return;
  }
  std::optional<base::ListValue> json =
      base::JSONReader::ReadList(*body, base::JSON_PARSE_RFC);
  if (!json) {
    SetState(State::kFailed);
    return;
  }
  // The highest published version, drafts aside, that has an installer and
  // its checksum.
  Release best;
  best.version = version_info::GetVersion();
  for (const base::Value& entry : *json) {
    const base::DictValue* release = entry.GetIfDict();
    if (!release || release->FindBool("draft").value_or(true)) {
      continue;
    }
    const std::string* tag = release->FindString("tag_name");
    if (!tag) {
      continue;
    }
    base::Version version(
        base::TrimString(*tag, "vV", base::TRIM_LEADING));
    if (!version.IsValid() || version <= best.version) {
      continue;
    }
    const base::ListValue* assets = release->FindList("assets");
    if (!assets) {
      continue;
    }
    std::string installer_name;
    std::string installer_url;
    for (const base::Value& entry_asset : *assets) {
      const base::DictValue* asset = entry_asset.GetIfDict();
      if (!asset) {
        continue;
      }
      const std::string* name = asset->FindString("name");
      const std::string* url = asset->FindString("browser_download_url");
      if (name && url && base::EndsWith(*name, kInstallerSuffix)) {
        installer_name = *name;
        installer_url = *url;
      }
    }
    std::string checksum_url;
    for (const base::Value& entry_asset : *assets) {
      const base::DictValue* asset = entry_asset.GetIfDict();
      if (!asset) {
        continue;
      }
      const std::string* name = asset->FindString("name");
      const std::string* url = asset->FindString("browser_download_url");
      if (name && url && !installer_name.empty() &&
          *name == installer_name + kChecksumSuffix) {
        checksum_url = *url;
      }
    }
    if (installer_url.empty() || checksum_url.empty()) {
      continue;
    }
    best = {std::move(version), std::move(installer_url),
            std::move(checksum_url)};
  }
  if (best.installer_url.empty()) {
    SetState(State::kUpToDate);
    return;
  }
  release_ = std::move(best);
  status_.version = release_.version.GetString();
  // Installed already, waiting for a restart?
  const base::Version installed = InstallUtil::GetChromeVersion(
      GetInstallKind() == InstallKind::kAllUsers);
  if (installed.IsValid() && installed >= release_.version) {
    SetState(State::kInstalled);
    return;
  }
  loader_ = MakeLoader(release_.checksum_url);
  loader_->DownloadToString(
      g_browser_process->shared_url_loader_factory().get(),
      base::BindOnce(&Updater::OnChecksumDownloaded,
                     weak_factory_.GetWeakPtr()),
      4096);
}

void Updater::OnChecksumDownloaded(std::optional<std::string> body) {
  // "<64 hex digits>  <file name>", as sha256sum writes it.
  std::string hash =
      body ? base::ToLowerASCII(body->substr(0, 64)) : std::string();
  if (hash.size() != 64 || !base::ContainsOnlyChars(hash, "0123456789abcdef")) {
    SetState(State::kFailed);
    return;
  }
  expected_sha256_ = std::move(hash);
  SetState(State::kDownloading, 0);
  loader_ = MakeLoader(release_.installer_url);
  loader_->SetOnResponseStartedCallback(base::BindOnce(
      [](Updater* self, const GURL&,
         const network::mojom::URLResponseHead& head) {
        self->installer_size_ = head.content_length;
      },
      base::Unretained(this)));
  loader_->SetOnDownloadProgressCallback(base::BindRepeating(
      &Updater::OnDownloadProgress, base::Unretained(this)));
  loader_->DownloadToTempFile(
      g_browser_process->shared_url_loader_factory().get(),
      base::BindOnce(&Updater::OnInstallerDownloaded,
                     weak_factory_.GetWeakPtr()),
      kMaxInstallerSize);
}

void Updater::OnDownloadProgress(uint64_t current) {
  if (installer_size_ <= 0) {
    return;
  }
  const int progress = static_cast<int>(
      std::min<uint64_t>(99, current * 100 / installer_size_));
  if (progress != status_.progress) {
    SetState(State::kDownloading, progress);
  }
}

void Updater::OnInstallerDownloaded(base::FilePath path) {
  loader_.reset();
  if (path.empty()) {
    SetState(State::kFailed);
    return;
  }
  SetState(State::kInstalling, 100);
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&PrepareInstaller, std::move(path), expected_sha256_),
      base::BindOnce(
          [](base::WeakPtr<Updater> self, base::FilePath installer) {
            if (!self) {
              return;
            }
            self->installer_ = installer;
            self->OnInstallerVerified(!installer.empty());
          },
          weak_factory_.GetWeakPtr()));
}

void Updater::OnInstallerVerified(bool ok) {
  if (!ok) {
    SetState(State::kFailed);
    return;
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE,
      {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
       base::TaskShutdownBehavior::CONTINUE_ON_SHUTDOWN},
      base::BindOnce(&RunInstaller, installer_),
      base::BindOnce(&Updater::OnInstallerFinished,
                     weak_factory_.GetWeakPtr()));
}

void Updater::OnInstallerFinished(bool ok) {
  installer_.clear();
  SetState(ok ? State::kInstalled : State::kFailed);
}

}  // namespace elvind::updater

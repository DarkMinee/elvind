// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/sync/elvind_sync_handler.h"

#include <optional>
#include <string>
#include <utility>

#include "base/base64.h"
#include "base/command_line.h"
#include "base/functional/bind.h"
#include "base/json/json_writer.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/time/time.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sync/device_info_sync_service_factory.h"
#include "chrome/browser/sync/sync_service_factory.h"
#include "chrome/common/channel_info.h"
#include "components/qr_code_generator/qr_code_generator.h"
#include "components/sync/base/sync_util.h"
#include "components/sync/base/user_selectable_type.h"
#include "components/sync/service/sync_service.h"
#include "components/sync/service/sync_service_impl.h"
#include "components/sync/service/sync_user_settings.h"
#include "components/sync_device_info/device_info.h"
#include "components/sync_device_info/device_info_sync_service.h"
#include "components/sync_device_info/local_device_info_provider.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_ui.h"
#include "elvind/sync/sync_code.h"
#include "net/http/http_request_headers.h"
#include "net/http/http_response_headers.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "url/gurl.h"

namespace elvind::sync {

namespace {

using syncer::UserSelectableType;

// The data types shown in Settings, in this order. History is shown but
// cannot be turned on yet ("Coming soon", decision of 2026-12-18).
constexpr UserSelectableType kShownTypes[] = {
    UserSelectableType::kBookmarks,   UserSelectableType::kPasswords,
    UserSelectableType::kPreferences, UserSelectableType::kExtensions,
    UserSelectableType::kThemes,      UserSelectableType::kReadingList,
    UserSelectableType::kTabs,        UserSelectableType::kSavedTabGroups,
    UserSelectableType::kAutofill,    UserSelectableType::kHistory,
};

// The words as a QR code, drawn as SVG (black modules on white, 4 modules of
// quiet zone), so the page can show it without any image decoding.
std::string QrSvg(const std::string& words) {
  auto code = qr_code_generator::GenerateCode(base::as_byte_span(words));
  if (!code.has_value()) {
    return std::string();
  }
  const int size = code->qr_size;
  const int full = size + 8;
  std::string path;
  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x) {
      if (code->data[y * size + x] & 1) {
        base::StrAppend(&path, {"M", base::NumberToString(x + 4), " ",
                                base::NumberToString(y + 4), "h1v1h-1z"});
      }
    }
  }
  const std::string n = base::NumberToString(full);
  return base::StrCat(
      {"<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 ", n, " ", n,
       "\" shape-rendering=\"crispEdges\"><rect width=\"", n, "\" height=\"",
       n, "\" fill=\"#fff\"/><path fill=\"#000\" d=\"", path, "\"/></svg>"});
}

// The page shows the QR code as an image from a data: URL (no innerHTML).
base::DictValue CodeDict(const std::string& words) {
  return base::DictValue().Set("words", words).Set(
      "qrDataUrl",
      "data:image/svg+xml;base64," + base::Base64Encode(QrSvg(words)));
}

std::string StateName(syncer::SyncService::TransportState state) {
  using State = syncer::SyncService::TransportState;
  switch (state) {
    case State::DISABLED:
      return "off";
    case State::PAUSED:
      return "paused";
    case State::START_DEFERRED:
    case State::INITIALIZING:
    case State::PENDING_DESIRED_CONFIGURATION:
    case State::CONFIGURING:
      return "starting";
    case State::ACTIVE:
      return "active";
  }
  return "off";
}

constexpr net::NetworkTrafficAnnotationTag kStatusAnnotation =
    net::DefineNetworkTrafficAnnotation("elvind_sync_server_status", R"(
      semantics {
        sender: "Elvind Sync settings"
        description:
          "Asks Elvind's sync server whether it is busy (today's usage past "
          "80% of its free plan), to show a notice on the Sync settings page."
        trigger: "The user opens Settings > Sync."
        data: "None. No cookies, no sync data, no code."
        destination: OTHER
        destination_other: "Elvind's sync server."
      }
      policy {
        cookies_allowed: NO
        setting: "Only sent while the Sync settings page is open."
        policy_exception_justification: "Not implemented."
      })");

constexpr net::NetworkTrafficAnnotationTag kLeaveAnnotation =
    net::DefineNetworkTrafficAnnotation("elvind_sync_leave", R"(
      semantics {
        sender: "Elvind Sync settings"
        description:
          "Tells Elvind's sync server that this device leaves its sync group, "
          "so that the other devices stop listing it."
        trigger: "The user chooses Leave in Settings > Sync."
        data:
          "The sync group's access token (signed on this device) and this "
          "device's random sync id. No sync data."
        destination: OTHER
        destination_other: "Elvind's sync server."
      }
      policy {
        cookies_allowed: NO
        setting: "Only sent when the user leaves the sync group."
        policy_exception_justification: "Not implemented."
      })");

// <sync url>/<path>: the sync URL ends with /v2 for Elvind's server.
GURL SyncServerUrl(const std::string& path) {
  std::string spec = syncer::GetSyncServiceURL(
                         *base::CommandLine::ForCurrentProcess(),
                         chrome::GetChannel())
                         .spec();
  if (!spec.ends_with('/')) {
    spec += '/';
  }
  const GURL url(spec + path);
  return url.is_valid() && url.SchemeIsHTTPOrHTTPS() ? url : GURL();
}

// Fire and forget: the loader owns itself until the answer (or an error)
// arrives, so leaving works even if the Settings page closes at once.
void SendLeave(Profile* profile, const std::string& words,
               const std::string& cache_guid) {
  const std::optional<Seed> seed = WordsToSeed(words);
  const GURL url = SyncServerUrl("leave/");
  if (!seed || cache_guid.empty() || !url.is_valid()) {
    return;
  }
  const std::string token = MakeAccessToken(
      DeriveAuthKeys(*seed),
      base::Time::Now().InMillisecondsSinceUnixEpoch());
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = url;
  request->method = "POST";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->headers.SetHeader(net::HttpRequestHeaders::kAuthorization,
                             "Bearer " + token);
  std::unique_ptr<network::SimpleURLLoader> loader =
      network::SimpleURLLoader::Create(std::move(request), kLeaveAnnotation);
  loader->AttachStringForUpload(
      base::WriteJson(base::DictValue().Set("device", cache_guid))
          .value_or("{}"),
      "application/json");
  loader->SetTimeoutDuration(base::Seconds(10));
  network::SimpleURLLoader* raw = loader.get();
  raw->DownloadHeadersOnly(
      profile->GetDefaultStoragePartition()
          ->GetURLLoaderFactoryForBrowserProcess()
          .get(),
      base::BindOnce(
          [](std::unique_ptr<network::SimpleURLLoader>,
             scoped_refptr<net::HttpResponseHeaders>) {},
          std::move(loader)));
}

// {"busy": true} from the server. A plain text check: the answer is tiny and
// fixed, so there is no need to run a JSON parser in the browser process.
bool IsBusy(const std::string& body) {
  std::string compact;
  for (char c : body) {
    if (c != ' ' && c != '\n' && c != '\r' && c != '\t') {
      compact += c;
    }
  }
  return compact.find("\"busy\":true") != std::string::npos;
}

}  // namespace

ElvindSyncHandler::ElvindSyncHandler(Profile* profile) : profile_(profile) {}

ElvindSyncHandler::~ElvindSyncHandler() = default;

syncer::SyncService* ElvindSyncHandler::sync_service() const {
  return SyncServiceFactory::GetForProfile(profile_);
}

syncer::DeviceInfoTracker* ElvindSyncHandler::device_tracker() const {
  syncer::DeviceInfoSyncService* service =
      DeviceInfoSyncServiceFactory::GetForProfile(profile_);
  return service ? service->GetDeviceInfoTracker() : nullptr;
}

void ElvindSyncHandler::RegisterMessages() {
  web_ui()->RegisterMessageCallback(
      "elvindSyncGetStatus",
      base::BindRepeating(&ElvindSyncHandler::HandleGetStatus,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "elvindSyncNewCode",
      base::BindRepeating(&ElvindSyncHandler::HandleNewCode,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "elvindSyncGetCode",
      base::BindRepeating(&ElvindSyncHandler::HandleGetCode,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "elvindSyncJoin", base::BindRepeating(&ElvindSyncHandler::HandleJoin,
                                            base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "elvindSyncSetType",
      base::BindRepeating(&ElvindSyncHandler::HandleSetType,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "elvindSyncGetServerBusy",
      base::BindRepeating(&ElvindSyncHandler::HandleGetServerBusy,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "elvindSyncLeave", base::BindRepeating(&ElvindSyncHandler::HandleLeave,
                                             base::Unretained(this)));
}

void ElvindSyncHandler::OnJavascriptAllowed() {
  if (syncer::SyncService* sync = sync_service()) {
    sync_observation_.Observe(sync);
  }
  if (syncer::DeviceInfoTracker* tracker = device_tracker()) {
    device_observation_.Observe(tracker);
  }
}

void ElvindSyncHandler::OnJavascriptDisallowed() {
  sync_observation_.Reset();
  device_observation_.Reset();
  status_loader_.reset();
  busy_callbacks_.clear();
  weak_factory_.InvalidateWeakPtrs();
}

void ElvindSyncHandler::OnStateChanged(syncer::SyncService* sync) {
  PushStatus();
}

void ElvindSyncHandler::OnSyncShutdown(syncer::SyncService* sync) {
  sync_observation_.Reset();
}

void ElvindSyncHandler::OnDeviceInfoChange() {
  PushStatus();
}

void ElvindSyncHandler::PushStatus() {
  if (IsJavascriptAllowed()) {
    FireWebUIListener("elvind-sync-status-changed", GetStatus());
  }
}

base::DictValue ElvindSyncHandler::GetStatus() const {
  base::DictValue status;
  auto* sync = static_cast<syncer::SyncServiceImpl*>(sync_service());
  const bool in_chain = sync && !sync->GetElvindSyncCode().empty();
  status.Set("inChain", in_chain);
  if (!in_chain) {
    return status;
  }
  status.Set("state", StateName(sync->GetTransportState()));
  status.Set("lastSynced",
             sync->GetLastSyncedTimeForDebugging().InMillisecondsFSinceUnixEpoch());

  base::ListValue devices;
  if (syncer::DeviceInfoTracker* tracker = device_tracker()) {
    std::string local_guid;
    if (syncer::DeviceInfoSyncService* service =
            DeviceInfoSyncServiceFactory::GetForProfile(profile_)) {
      if (const syncer::DeviceInfo* local =
              service->GetLocalDeviceInfoProvider()->GetLocalDeviceInfo()) {
        local_guid = local->guid();
      }
    }
    for (const syncer::DeviceInfo* device : tracker->GetAllDeviceInfo()) {
      devices.Append(
          base::DictValue()
              .Set("name", device->client_name())
              .Set("isThisDevice", device->guid() == local_guid)
              .Set("formFactor", static_cast<int>(device->form_factor()))
              .Set("lastUpdated", device->last_updated_timestamp()
                                      .InMillisecondsFSinceUnixEpoch()));
    }
  }
  status.Set("devices", std::move(devices));

  base::ListValue types;
  const syncer::UserSelectableTypeSet selected =
      sync->GetUserSettings()->GetSelectedTypes();
  for (UserSelectableType type : kShownTypes) {
    const bool coming_soon = type == UserSelectableType::kHistory;
    types.Append(base::DictValue()
                     .Set("id", syncer::GetUserSelectableTypeName(type))
                     .Set("selected", !coming_soon && selected.Has(type))
                     .Set("comingSoon", coming_soon));
  }
  status.Set("types", std::move(types));
  return status;
}

void ElvindSyncHandler::HandleGetStatus(const base::ListValue& args) {
  AllowJavascript();
  ResolveJavascriptCallback(args[0], GetStatus());
}

void ElvindSyncHandler::HandleNewCode(const base::ListValue& args) {
  AllowJavascript();
  ResolveJavascriptCallback(args[0], CodeDict(SeedToWords(NewSeed())));
}

void ElvindSyncHandler::HandleGetCode(const base::ListValue& args) {
  AllowJavascript();
  auto* sync = static_cast<syncer::SyncServiceImpl*>(sync_service());
  const std::string words = sync ? sync->GetElvindSyncCode() : std::string();
  ResolveJavascriptCallback(args[0], words.empty() ? base::DictValue()
                                                   : CodeDict(words));
}

void ElvindSyncHandler::HandleJoin(const base::ListValue& args) {
  AllowJavascript();
  const std::string* words = args[1].GetIfString();
  auto* sync = static_cast<syncer::SyncServiceImpl*>(sync_service());
  const bool valid = sync && words && NormalizeWords(*words).has_value();
  if (valid) {
    sync->SetElvindSyncCode(*words);
  }
  ResolveJavascriptCallback(args[0], base::Value(valid));
}

void ElvindSyncHandler::HandleSetType(const base::ListValue& args) {
  const std::string* id = args[0].GetIfString();
  const std::optional<bool> on = args[1].GetIfBool();
  syncer::SyncService* sync = sync_service();
  if (!sync || !id || !on) {
    return;
  }
  const std::optional<UserSelectableType> type =
      syncer::GetUserSelectableTypeFromString(*id);
  if (!type || *type == UserSelectableType::kHistory) {
    return;  // History is not offered yet.
  }
  sync->GetUserSettings()->SetSelectedType(*type, *on);
}

void ElvindSyncHandler::HandleLeave(const base::ListValue& args) {
  auto* sync = static_cast<syncer::SyncServiceImpl*>(sync_service());
  if (!sync) {
    return;
  }
  // Ask the server to remove this device from the others' lists, while the
  // code (and so the access token) is still known.
  std::string cache_guid;
  if (syncer::DeviceInfoSyncService* service =
          DeviceInfoSyncServiceFactory::GetForProfile(profile_)) {
    if (const syncer::DeviceInfo* local =
            service->GetLocalDeviceInfoProvider()->GetLocalDeviceInfo()) {
      cache_guid = local->guid();
    }
  }
  SendLeave(profile_, sync->GetElvindSyncCode(), cache_guid);
  sync->SetElvindSyncCode(std::string());
}

void ElvindSyncHandler::HandleGetServerBusy(const base::ListValue& args) {
  AllowJavascript();
  busy_callbacks_.push_back(args[0].Clone());
  if (status_loader_) {
    return;  // A request is already on its way.
  }
  const GURL status_url = SyncServerUrl("status");
  if (!status_url.is_valid()) {
    OnServerStatus(std::nullopt);
    return;
  }
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = status_url;
  request->method = "GET";
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  // The server answers with max-age=300: reopening the page within 5 minutes
  // uses the browser's HTTP cache and costs the server nothing.
  status_loader_ = network::SimpleURLLoader::Create(std::move(request),
                                                    kStatusAnnotation);
  status_loader_->SetTimeoutDuration(base::Seconds(10));
  status_loader_->DownloadToString(
      profile_->GetDefaultStoragePartition()
          ->GetURLLoaderFactoryForBrowserProcess()
          .get(),
      base::BindOnce(&ElvindSyncHandler::OnServerStatus,
                     weak_factory_.GetWeakPtr()),
      /*max_body_size=*/1024);
}

void ElvindSyncHandler::OnServerStatus(std::optional<std::string> body) {
  status_loader_.reset();
  const bool busy = body && IsBusy(*body);
  std::vector<base::Value> callbacks;
  callbacks.swap(busy_callbacks_);
  if (!IsJavascriptAllowed()) {
    return;
  }
  for (const base::Value& callback : callbacks) {
    ResolveJavascriptCallback(callback, base::Value(busy));
  }
}

}  // namespace elvind::sync

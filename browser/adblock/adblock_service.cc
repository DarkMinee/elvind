// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/adblock/adblock_service.h"

#include <array>
#include <utility>

#include "base/compiler_specific.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/no_destructor.h"
#include "base/path_service.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "chrome/browser/browser_process.h"
#include "chrome/common/chrome_paths.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "url/gurl.h"

namespace elvind::adblock {

namespace {

// Filter lists, in the order they are merged. The uBlock "unbreak" list
// holds exceptions that fix sites broken by the others.
constexpr auto kFilterLists = std::to_array<const char*>({
    "https://easylist.to/easylist/easylist.txt",
    "https://easylist.to/easylist/easyprivacy.txt",
    "https://easylist-downloads.adblockplus.org/easylistitaly.txt",
    "https://ublockorigin.github.io/uAssets/filters/filters.txt",
    "https://ublockorigin.github.io/uAssets/filters/privacy.txt",
    "https://ublockorigin.github.io/uAssets/filters/unbreak.txt",
});

// Bump when kFilterLists or the engine changes, so that the saved engine
// is rebuilt.
constexpr char kEngineFile[] = "engine-1.dat";
constexpr base::TimeDelta kUpdateInterval = base::Hours(24);
constexpr base::TimeDelta kCheckInterval = base::Hours(1);
constexpr size_t kMaxListSize =
    network::SimpleURLLoader::kMaxBoundedStringDownloadSize;

constexpr net::NetworkTrafficAnnotationTag kTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("elvind_adblock_filter_lists", R"(
        semantics {
          sender: "Elvind ad blocker"
          description:
            "Downloads the public filter lists (EasyList, EasyPrivacy, "
            "uBlock filters) used to block ads and trackers."
          trigger: "At start, then once a day."
          data: "None: a plain request for a public file."
          destination: OTHER
        }
        policy {
          cookies_allowed: NO
          setting: "Settings > Privacy and security > Ad and tracker blocking."
          policy_exception_justification: "Not implemented."
        })");

std::string ListFileName(size_t index) {
  return "list-" + base::NumberToString(index) + ".txt";
}

}  // namespace

struct AdblockService::EngineBox {
  explicit EngineBox(rust::Box<ffi::Engine> engine)
      : engine(std::move(engine)) {}
  rust::Box<ffi::Engine> engine;
};

namespace {

// Thread pool: reads the engine saved on disk.
std::pair<std::unique_ptr<AdblockService::EngineBox>, bool> LoadCachedEngine(
    base::FilePath dir) {
  base::FilePath file = dir.AppendASCII(kEngineFile);
  base::File::Info info;
  if (!base::GetFileInfo(file, &info)) {
    return {nullptr, false};
  }
  std::optional<std::vector<uint8_t>> data = base::ReadFileToBytes(file);
  if (!data) {
    return {nullptr, false};
  }
  rust::Box<ffi::Engine> engine = ffi::empty_engine();
  if (!ffi::engine_from_serialized(
          rust::Slice<const uint8_t>(data->data(), data->size()), engine)) {
    LOG(WARNING) << "Elvind adblock: saved engine is not usable, rebuilding.";
    return {nullptr, false};
  }
  bool fresh = base::Time::Now() - info.last_modified < kUpdateInterval;
  return {std::make_unique<AdblockService::EngineBox>(std::move(engine)),
          fresh};
}

// Thread pool: saves the downloaded lists, builds the engine from them and
// saves it. A list that failed to download is taken from the last copy on
// disk, if any.
std::unique_ptr<AdblockService::EngineBox> BuildEngine(
    base::FilePath dir,
    std::vector<std::string> downloaded) {
  base::CreateDirectory(dir);
  rust::Vec<rust::String> lists;
  for (size_t i = 0; i < downloaded.size(); ++i) {
    base::FilePath file = dir.AppendASCII(ListFileName(i));
    std::string text = std::move(downloaded[i]);
    if (!text.empty()) {
      base::WriteFile(file, text);
    } else if (!base::ReadFileToString(file, &text)) {
      continue;
    }
    lists.push_back(rust::String::lossy(text));
  }
  if (lists.empty()) {
    return nullptr;
  }
  rust::Box<ffi::Engine> engine = ffi::engine_from_lists(lists);
  rust::Vec<uint8_t> data = engine->serialize();
  // SAFETY: rust::Vec owns `size()` bytes at `data()`.
  base::WriteFile(dir.AppendASCII(kEngineFile),
                  UNSAFE_BUFFERS(base::span<const uint8_t>(data.data(),
                                                           data.size())));
  return std::make_unique<AdblockService::EngineBox>(std::move(engine));
}

}  // namespace

// static
AdblockService* AdblockService::Get() {
  static base::NoDestructor<AdblockService> service;
  return service.get();
}

AdblockService::AdblockService() {
  ffi::init_domain_resolver();
  if (!base::PathService::Get(chrome::DIR_USER_DATA, &dir_)) {
    return;
  }
  dir_ = dir_.AppendASCII("Elvind Adblock");
  Start();
}

AdblockService::~AdblockService() = default;

void AdblockService::Start() {
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE,
      {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
       base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN},
      base::BindOnce(&LoadCachedEngine, dir_),
      base::BindOnce(
          [](base::WeakPtr<AdblockService> self,
             std::pair<std::unique_ptr<EngineBox>, bool> result) {
            if (self) {
              self->OnCachedEngineLoaded(std::move(result.first),
                                         result.second);
            }
          },
          weak_factory_.GetWeakPtr()));
  update_timer_.Start(FROM_HERE, kCheckInterval,
                      base::BindRepeating(&AdblockService::MaybeUpdateLists,
                                          base::Unretained(this)));
}

void AdblockService::OnCachedEngineLoaded(std::unique_ptr<EngineBox> engine,
                                          bool cache_is_fresh) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (engine) {
    engine_ = std::move(engine);
  }
  if (!cache_is_fresh) {
    MaybeUpdateLists();
  }
}

void AdblockService::MaybeUpdateLists() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (updating_) {
    return;
  }
  base::File::Info info;
  if (engine_ &&
      base::GetFileInfo(dir_.AppendASCII(kEngineFile), &info) &&
      base::Time::Now() - info.last_modified < kUpdateInterval) {
    return;
  }
  if (!g_browser_process || !g_browser_process->shared_url_loader_factory()) {
    return;
  }
  updating_ = true;
  next_list_ = 0;
  downloaded_.clear();
  DownloadNextList();
}

void AdblockService::DownloadNextList() {
  if (next_list_ >= std::size(kFilterLists)) {
    updating_ = false;
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE,
        {base::MayBlock(), base::TaskPriority::BEST_EFFORT,
         base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN},
        base::BindOnce(&BuildEngine, dir_, std::move(downloaded_)),
        base::BindOnce(&AdblockService::OnEngineBuilt,
                       weak_factory_.GetWeakPtr()));
    downloaded_.clear();
    return;
  }
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(kFilterLists[next_list_]);
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  loader_ = network::SimpleURLLoader::Create(std::move(request),
                                             kTrafficAnnotation);
  loader_->SetRetryOptions(
      2, network::SimpleURLLoader::RETRY_ON_NETWORK_CHANGE |
             network::SimpleURLLoader::RETRY_ON_5XX);
  loader_->DownloadToString(
      g_browser_process->shared_url_loader_factory().get(),
      base::BindOnce(&AdblockService::OnListDownloaded,
                     weak_factory_.GetWeakPtr()),
      kMaxListSize);
}

void AdblockService::OnListDownloaded(std::optional<std::string> body) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (!body) {
    LOG(WARNING) << "Elvind adblock: could not download "
                 << kFilterLists[next_list_];
  }
  downloaded_.push_back(body ? std::move(*body) : std::string());
  ++next_list_;
  loader_.reset();
  DownloadNextList();
}

void AdblockService::OnEngineBuilt(std::unique_ptr<EngineBox> engine) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (engine) {
    engine_ = std::move(engine);
  }
}

bool AdblockService::ShouldBlock(const GURL& url,
                                 const GURL& page_url,
                                 std::string_view type) const {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (!engine_ || !url.SchemeIsHTTPOrHTTPS()) {
    return false;
  }
  const std::string& spec = url.spec();
  const std::string& page = page_url.spec();
  ffi::CheckResult result = engine_->engine->check(
      rust::Str(spec.data(), spec.size()), rust::Str(page.data(), page.size()),
      rust::Str(type.data(), type.size()));
  return result.block;
}

std::optional<ffi::CosmeticResources> AdblockService::GetCosmeticResources(
    const GURL& url) const {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (!engine_ || !url.SchemeIsHTTPOrHTTPS()) {
    return std::nullopt;
  }
  const std::string& spec = url.spec();
  return engine_->engine->cosmetic_resources(
      rust::Str(spec.data(), spec.size()));
}

std::vector<std::string> AdblockService::GetHiddenClassIdSelectors(
    const std::vector<std::string>& classes,
    const std::vector<std::string>& ids,
    const std::vector<std::string>& exceptions) const {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  std::vector<std::string> result;
  if (!engine_) {
    return result;
  }
  auto to_rust = [](const std::vector<std::string>& in) {
    rust::Vec<rust::String> out;
    out.reserve(in.size());
    for (const std::string& s : in) {
      out.push_back(rust::String::lossy(s));
    }
    return out;
  };
  rust::Vec<rust::String> selectors = engine_->engine->hidden_class_id_selectors(
      to_rust(classes), to_rust(ids), to_rust(exceptions));
  result.reserve(selectors.size());
  for (const rust::String& s : selectors) {
    result.emplace_back(s.data(), s.size());
  }
  return result;
}

}  // namespace elvind::adblock

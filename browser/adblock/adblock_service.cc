// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/adblock/adblock_service.h"

#include <array>
#include <utility>

#include "base/base_paths.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/hash/hash.h"
#include "base/logging.h"
#include "base/no_destructor.h"
#include "base/path_service.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "chrome/browser/browser_process.h"
#include "chrome/common/chrome_paths.h"
#include "components/prefs/pref_service.h"
#include "elvind/adblock/adblock_prefs.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "third_party/blink/public/common/elvind/hidden_names.h"
#include "url/gurl.h"

namespace elvind::adblock {

namespace {

struct BuiltInList {
  const char* url;
  bool trusted;
};

// Filter lists, in the order they are merged. The uBlock lists may use
// trusted scriptlets. "Badware risks" blocks sites known for scams and
// malware (in place of Google Safe Browsing, ADR 8); the "unbreak" list
// holds exceptions that fix sites broken by the others.
constexpr auto kFilterLists = std::to_array<BuiltInList>({
    {"https://easylist.to/easylist/easylist.txt", false},
    {"https://easylist.to/easylist/easyprivacy.txt", false},
    {"https://easylist-downloads.adblockplus.org/easylistitaly.txt", false},
    {"https://ublockorigin.github.io/uAssets/filters/filters.txt", true},
    {"https://ublockorigin.github.io/uAssets/filters/privacy.txt", true},
    {"https://ublockorigin.github.io/uAssets/filters/badware.txt", true},
    {"https://ublockorigin.github.io/uAssets/filters/quick-fixes.txt", true},
    {"https://ublockorigin.github.io/uAssets/filters/unbreak.txt", true},
});

// Added when cookie notices are hidden, and at the "Aggressive" level. Only
// their hiding and blocking rules are used: with their scriptlets they press
// "Accept", or store the consent, on hundreds of sites, and Elvind never
// answers a notice for the user.
constexpr auto kCookieNoticeLists = std::to_array<BuiltInList>({
    {"https://secure.fanboy.co.nz/fanboy-cookiemonster.txt", false},
    {"https://ublockorigin.github.io/uAssets/filters/annoyances-cookies.txt",
     false},
});

// Elvind's own rules, added to those lists: sites where they only answer the
// notice, and the BBC, which stores a consent by itself if its notice is
// blocked instead of hidden.
constexpr char kCookieNoticeRules[] =
    "corriere.it,gazzetta.it,oggi.it##.privacy-cp-wall\n"
    "corriere.it,gazzetta.it,oggi.it##body.noScroll:style(position: static "
    "!important)\n"
    "@@||cdn.privacy-mgmt.com^$domain=bbc.com|bbc.co.uk\n"
    "bbc.com,bbc.co.uk##[id^=\"sp_message_container_\"]\n"
    "bbc.com,bbc.co.uk###cookiePrompt\n";

// Added at the "Aggressive" level only: other annoyances.
constexpr auto kAggressiveLists = std::to_array<BuiltInList>({
    {"https://ublockorigin.github.io/uAssets/filters/annoyances-others.txt",
     true},
});

// Bump when the lists or the engine change, so that the saved engine is
// rebuilt. One engine per blocking level, and one for the Standard level with
// cookie notices hidden.
constexpr char kEngineFile[] = "engine-2.dat";
constexpr char kCookieNoticesEngineFile[] = "engine-4-cookie-notices.dat";
constexpr char kAggressiveEngineFile[] = "engine-4-aggressive.dat";
// Next to each engine: its plain generic rules, one selector per line.
constexpr char kNamesExtension[] = ".names";
constexpr char kResourcesFile[] = "elvind_adblock_resources.json";
constexpr size_t kMaxCustomLists = 20;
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
            "uBlock filters) used to block ads, trackers and harmful "
            "sites, and the lists the user added in Settings."
          trigger: "At start, then once a day, and when the user adds a "
            "list."
          data: "None: a plain request for a public file."
          destination: OTHER
        }
        policy {
          cookies_allowed: NO
          setting: "Settings > Privacy and security > Ad and tracker blocking."
          policy_exception_justification: "Not implemented."
        })");

// The file a list is saved in, named after its address.
std::string ListFileName(const std::string& url) {
  return "list-" +
         base::NumberToString(base::PersistentHash(base::as_byte_span(url))) +
         ".txt";
}

std::string ReadResources(const base::FilePath& file) {
  std::string json;
  if (!file.empty() && !base::ReadFileToString(file, &json)) {
    LOG(WARNING) << "Elvind adblock: no scriptlet resources at " << file;
  }
  return json;
}

}  // namespace

struct AdblockService::EngineBox {
  explicit EngineBox(rust::Box<ffi::Engine> engine)
      : engine(std::move(engine)) {}
  rust::Box<ffi::Engine> engine;
  base::ReadOnlySharedMemoryRegion hidden_names;
};

namespace {

void UseResources(ffi::Engine& engine, const std::string& json) {
  if (!json.empty() && !engine.use_resources(rust::Str(json.data(),
                                                       json.size()))) {
    LOG(WARNING) << "Elvind adblock: scriptlet resources do not parse.";
  }
}

// Thread pool: reads the engine saved on disk.
std::pair<std::unique_ptr<AdblockService::EngineBox>, bool> LoadCachedEngine(
    base::FilePath dir,
    base::FilePath resources_file,
    std::string engine_file) {
  base::FilePath file = dir.AppendASCII(engine_file);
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
  UseResources(*engine, ReadResources(resources_file));
  bool fresh = base::Time::Now() - info.last_modified < kUpdateInterval;
  auto box = std::make_unique<AdblockService::EngineBox>(std::move(engine));
  std::string names;
  if (base::ReadFileToString(dir.AppendASCII(engine_file + kNamesExtension),
                             &names)) {
    box->hidden_names = blink::ElvindHiddenNames::Create(
        base::SplitString(names, "\n", base::TRIM_WHITESPACE,
                          base::SPLIT_WANT_NONEMPTY));
  }
  return {std::move(box), fresh};
}

// A list to build the engine with: where it comes from, and its text if
// it was just downloaded (else empty, and the copy on disk is used).
struct ListInput {
  std::string url;
  bool trusted = false;
  bool hide_only = false;
  std::string text;
};

// Thread pool: saves the downloaded lists, builds the engine from them and
// the custom rules, and saves it. A list that failed to download is taken
// from the last copy on disk, if any.
std::unique_ptr<AdblockService::EngineBox> BuildEngine(
    base::FilePath dir,
    base::FilePath resources_file,
    std::vector<ListInput> inputs,
    std::string custom_rules,
    std::string engine_file) {
  base::CreateDirectory(dir);
  rust::Vec<rust::String> lists;
  rust::Vec<uint8_t> trusted;
  rust::Vec<uint8_t> hide_only;
  bool cookie_notices = false;
  for (ListInput& input : inputs) {
    base::FilePath file = dir.AppendASCII(ListFileName(input.url));
    std::string text = std::move(input.text);
    if (!text.empty()) {
      base::WriteFile(file, text);
    } else if (!base::ReadFileToString(file, &text)) {
      continue;
    }
    lists.push_back(rust::String::lossy(text));
    trusted.push_back(input.trusted ? 1 : 0);
    hide_only.push_back(input.hide_only ? 1 : 0);
    cookie_notices |= input.hide_only;
  }
  if (lists.empty()) {
    return nullptr;
  }
  if (cookie_notices) {
    lists.push_back(rust::String(kCookieNoticeRules));
    trusted.push_back(0);
    hide_only.push_back(1);
  }
  if (!custom_rules.empty()) {
    lists.push_back(rust::String::lossy(custom_rules));
    trusted.push_back(0);
    hide_only.push_back(0);
  }
  rust::Box<ffi::Engine> engine =
      ffi::engine_from_lists(lists, trusted, hide_only);
  rust::Vec<uint8_t> data = engine->serialize();
  // SAFETY: rust::Vec owns `size()` bytes at `data()`.
  base::WriteFile(dir.AppendASCII(engine_file),
                  UNSAFE_BUFFERS(base::span<const uint8_t>(data.data(),
                                                           data.size())));
  std::vector<std::string> names;
  for (const rust::String& name : engine->plain_generic_selectors(lists)) {
    names.emplace_back(name.data(), name.size());
  }
  base::WriteFile(dir.AppendASCII(engine_file + kNamesExtension),
                  base::JoinString(names, "\n"));
  UseResources(*engine, ReadResources(resources_file));
  auto box = std::make_unique<AdblockService::EngineBox>(std::move(engine));
  box->hidden_names = blink::ElvindHiddenNames::Create(names);
  return box;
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
  base::FilePath assets;
  if (base::PathService::Get(base::DIR_ASSETS, &assets)) {
    resources_file_ = assets.AppendASCII(kResourcesFile);
  }
  if (g_browser_process && g_browser_process->local_state()) {
    local_state_registrar_.Init(g_browser_process->local_state());
    local_state_registrar_.Add(
        kCustomListsPref,
        base::BindRepeating(&AdblockService::OnCustomListsChanged,
                            base::Unretained(this)));
    local_state_registrar_.Add(
        kCustomRulesPref, base::BindRepeating(&AdblockService::RebuildFromDisk,
                                              base::Unretained(this)));
    for (const char* pref : {kAggressivePref, kHideCookieNoticesPref}) {
      local_state_registrar_.Add(
          pref, base::BindRepeating(&AdblockService::OnLevelChanged,
                                    base::Unretained(this)));
    }
  }
  Start();
}

AdblockService::~AdblockService() = default;

void AdblockService::Start() {
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE,
      {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
       base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN},
      base::BindOnce(&LoadCachedEngine, dir_, resources_file_,
                     GetEngineFile()),
      base::BindOnce(
          [](base::WeakPtr<AdblockService> self,
             std::pair<std::unique_ptr<EngineBox>, bool> result) {
            if (self) {
              self->OnCachedEngineLoaded(std::move(result.first),
                                         result.second);
            }
          },
          weak_factory_.GetWeakPtr()));
  update_timer_.Start(
      FROM_HERE, kCheckInterval,
      base::BindRepeating(&AdblockService::MaybeUpdateLists,
                          base::Unretained(this), /*force=*/false));
}

std::vector<AdblockService::ListSource> AdblockService::GetListSources()
    const {
  std::vector<ListSource> sources;
  for (const BuiltInList& list : kFilterLists) {
    sources.push_back({list.url, list.trusted});
  }
  PrefService* local_state =
      g_browser_process ? g_browser_process->local_state() : nullptr;
  if (!local_state) {
    return sources;
  }
  const bool aggressive = local_state->GetBoolean(kAggressivePref);
  if (aggressive || local_state->GetBoolean(kHideCookieNoticesPref)) {
    for (const BuiltInList& list : kCookieNoticeLists) {
      sources.push_back({list.url, list.trusted, /*hide_only=*/true});
    }
  }
  if (aggressive) {
    for (const BuiltInList& list : kAggressiveLists) {
      sources.push_back({list.url, list.trusted});
    }
  }
  size_t custom = 0;
  for (std::string_view line : base::SplitStringPiece(
           local_state->GetString(kCustomListsPref), "\n",
           base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
    GURL url(line);
    if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS() ||
        ++custom > kMaxCustomLists) {
      continue;
    }
    sources.push_back({url.spec(), false});
  }
  return sources;
}

std::string AdblockService::GetCustomRules() const {
  PrefService* local_state =
      g_browser_process ? g_browser_process->local_state() : nullptr;
  return local_state ? local_state->GetString(kCustomRulesPref)
                     : std::string();
}

std::string AdblockService::GetEngineFile() const {
  PrefService* local_state =
      g_browser_process ? g_browser_process->local_state() : nullptr;
  if (!local_state) {
    return kEngineFile;
  }
  if (local_state->GetBoolean(kAggressivePref)) {
    return kAggressiveEngineFile;
  }
  return local_state->GetBoolean(kHideCookieNoticesPref)
             ? kCookieNoticesEngineFile
             : kEngineFile;
}

void AdblockService::OnLevelChanged() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (updating_) {
    // The download in progress is for the old level: start again after it.
    pending_update_ = true;
    return;
  }
  // The lists of the other level may be on disk already: then the engine is
  // only rebuilt; else they are downloaded.
  bool all_on_disk = true;
  for (const ListSource& source : GetListSources()) {
    all_on_disk &=
        base::PathExists(dir_.AppendASCII(ListFileName(source.url)));
  }
  if (all_on_disk) {
    RebuildFromDisk();
  } else {
    MaybeUpdateLists(/*force=*/true);
  }
}

void AdblockService::OnCachedEngineLoaded(std::unique_ptr<EngineBox> engine,
                                          bool cache_is_fresh) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (engine) {
    engine_ = std::move(engine);
  }
  if (!cache_is_fresh) {
    MaybeUpdateLists();
  } else if (engine_ && !engine_->hidden_names.IsValid()) {
    // Saved by a version without them.
    RebuildFromDisk();
  }
}

void AdblockService::OnCustomListsChanged() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  // Downloads all lists: the ones already on disk are small to fetch again
  // compared to keeping track of which are new.
  MaybeUpdateLists(/*force=*/true);
}

void AdblockService::MaybeUpdateLists(bool force) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (updating_) {
    pending_update_ |= force;
    return;
  }
  base::File::Info info;
  if (!force && engine_ &&
      base::GetFileInfo(dir_.AppendASCII(GetEngineFile()), &info) &&
      base::Time::Now() - info.last_modified < kUpdateInterval) {
    return;
  }
  if (!g_browser_process || !g_browser_process->shared_url_loader_factory()) {
    return;
  }
  updating_ = true;
  sources_ = GetListSources();
  next_list_ = 0;
  downloaded_.clear();
  DownloadNextList();
}

void AdblockService::DownloadNextList() {
  if (next_list_ >= sources_.size()) {
    updating_ = false;
    BuildFrom(std::move(downloaded_));
    downloaded_.clear();
    if (pending_update_) {
      pending_update_ = false;
      MaybeUpdateLists(/*force=*/true);
    }
    return;
  }
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(sources_[next_list_].url);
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
                 << sources_[next_list_].url;
  }
  downloaded_.push_back(body ? std::move(*body) : std::string());
  ++next_list_;
  loader_.reset();
  DownloadNextList();
}

void AdblockService::RebuildFromDisk() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (updating_) {
    // The build at the end of the download reads the rules again.
    return;
  }
  sources_ = GetListSources();
  BuildFrom(std::vector<std::string>(sources_.size()));
}

void AdblockService::BuildFrom(std::vector<std::string> downloaded) {
  std::vector<ListInput> inputs;
  for (size_t i = 0; i < sources_.size(); ++i) {
    inputs.push_back({sources_[i].url, sources_[i].trusted,
                      sources_[i].hide_only,
                      i < downloaded.size() ? std::move(downloaded[i])
                                            : std::string()});
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE,
      {base::MayBlock(), base::TaskPriority::BEST_EFFORT,
       base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN},
      base::BindOnce(&BuildEngine, dir_, resources_file_, std::move(inputs),
                     GetCustomRules(), GetEngineFile()),
      base::BindOnce(&AdblockService::OnEngineBuilt,
                     weak_factory_.GetWeakPtr()));
}

void AdblockService::OnEngineBuilt(std::unique_ptr<EngineBox> engine) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (engine) {
    engine_ = std::move(engine);
  }
}

bool AdblockService::ShouldBlock(const GURL& url,
                                 const GURL& page_url,
                                 std::string_view type,
                                 std::string* redirect) const {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (!engine_ || !url.SchemeIsHTTPOrHTTPS()) {
    return false;
  }
  const std::string& spec = url.spec();
  const std::string& page = page_url.spec();
  ffi::CheckResult result = engine_->engine->check(
      rust::Str(spec.data(), spec.size()), rust::Str(page.data(), page.size()),
      rust::Str(type.data(), type.size()));
  if (result.block && redirect) {
    redirect->assign(result.redirect.data(), result.redirect.size());
  }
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

base::ReadOnlySharedMemoryRegion AdblockService::GetHiddenNames() const {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  return engine_ && engine_->hidden_names.IsValid()
             ? engine_->hidden_names.Duplicate()
             : base::ReadOnlySharedMemoryRegion();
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

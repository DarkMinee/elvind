// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Keeps the adblock-rust engine for the whole browser (ADR 9): loads the
// engine saved on disk at start, downloads the filter lists once a day and
// rebuilds the engine from them in the background. The lists are the
// built-in ones, then the user's own lists and rules (Local State prefs,
// shared by all profiles like the engine). The scriptlets and redirect
// resources come from elvind_adblock_resources.json, next to Elvind.

#ifndef ELVIND_ADBLOCK_ADBLOCK_SERVICE_H_
#define ELVIND_ADBLOCK_ADBLOCK_SERVICE_H_

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/files/file_path.h"
#include "base/memory/read_only_shared_memory_region.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/sequence_checker.h"
#include "base/timer/timer.h"
#include "components/prefs/pref_change_registrar.h"
#include "elvind/adblock/rs/lib.rs.h"

class GURL;

namespace network {
class SimpleURLLoader;
}

namespace elvind::adblock {

class AdblockService {
 public:
  // The service of the browser process. Created at first use, on the UI
  // thread, and never destroyed.
  static AdblockService* Get();

  AdblockService(const AdblockService&) = delete;
  AdblockService& operator=(const AdblockService&) = delete;

  // True once an engine with rules is loaded.
  bool ready() const { return engine_ != nullptr; }

  // Whether a request to `url`, made by a page whose address is `page_url`,
  // should be blocked. `type` is a request type of the filter syntax, such
  // as "script" or "image". If the request is blocked and a `$redirect`
  // rule gives a harmless replacement, `redirect` is set to it as a data:
  // URL.
  bool ShouldBlock(const GURL& url,
                   const GURL& page_url,
                   std::string_view type,
                   std::string* redirect = nullptr) const;

  // CSS selectors to hide on `url`, and the data to ask for the generic
  // selectors once the page's classes and ids are known.
  std::optional<ffi::CosmeticResources> GetCosmeticResources(
      const GURL& url) const;

  std::vector<std::string> GetHiddenClassIdSelectors(
      const std::vector<std::string>& classes,
      const std::vector<std::string>& ids,
      const std::vector<std::string>& exceptions) const;

  // The classes and ids that plain generic rules hide on every page, as a
  // blink::ElvindHiddenNames (ADR 20). Invalid until they are known.
  base::ReadOnlySharedMemoryRegion GetHiddenNames() const;

  // Owns an engine. Public only for the helpers that build it in the
  // background.
  struct EngineBox;

 private:
  friend class base::NoDestructor<AdblockService>;

  AdblockService();
  ~AdblockService();

  // A filter list to download.
  struct ListSource {
    std::string url;
    // May use trusted scriptlets: the lists of uBlock Origin itself.
    bool trusted = false;
    // Its scriptlets are left out: the lists against cookie notices, which
    // would press "Accept" on some sites.
    bool hide_only = false;
  };

  void Start();
  void OnCachedEngineLoaded(std::unique_ptr<EngineBox> engine,
                            bool cache_is_fresh);
  // Downloads the lists if the engine is older than a day, or always with
  // `force`.
  void MaybeUpdateLists(bool force = false);
  void DownloadNextList();
  void OnListDownloaded(std::optional<std::string> body);
  // Rebuilds the engine from the lists on disk, with the current custom
  // rules: after they change.
  void RebuildFromDisk();
  void BuildFrom(std::vector<std::string> downloaded);
  void OnEngineBuilt(std::unique_ptr<EngineBox> engine);
  void OnCustomListsChanged();
  // The blocking level, or whether cookie notices are hidden, changed:
  // builds the engine for it.
  void OnLevelChanged();
  // The file the engine of the current level is saved in.
  std::string GetEngineFile() const;

  // The built-in lists, then the custom ones.
  std::vector<ListSource> GetListSources() const;
  std::string GetCustomRules() const;

  base::FilePath dir_;
  base::FilePath resources_file_;
  std::unique_ptr<EngineBox> engine_;
  PrefChangeRegistrar local_state_registrar_;

  // List download in progress: the lists to download, the index of the
  // next one and the lists downloaded so far. `pending_update_`: the
  // custom lists changed during the download.
  bool updating_ = false;
  bool pending_update_ = false;
  std::vector<ListSource> sources_;
  size_t next_list_ = 0;
  std::vector<std::string> downloaded_;
  std::unique_ptr<network::SimpleURLLoader> loader_;

  base::RepeatingTimer update_timer_;

  SEQUENCE_CHECKER(sequence_checker_);
  base::WeakPtrFactory<AdblockService> weak_factory_{this};
};

}  // namespace elvind::adblock

#endif  // ELVIND_ADBLOCK_ADBLOCK_SERVICE_H_

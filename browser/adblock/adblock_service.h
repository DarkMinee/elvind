// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Keeps the adblock-rust engine for the whole browser (ADR 9): loads the
// engine saved on disk at start, downloads the filter lists once a day and
// rebuilds the engine from them in the background.

#ifndef ELVIND_ADBLOCK_ADBLOCK_SERVICE_H_
#define ELVIND_ADBLOCK_ADBLOCK_SERVICE_H_

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/files/file_path.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/sequence_checker.h"
#include "base/timer/timer.h"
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
  // as "script" or "image".
  bool ShouldBlock(const GURL& url,
                   const GURL& page_url,
                   std::string_view type) const;

  // CSS selectors to hide on `url`, and the data to ask for the generic
  // selectors once the page's classes and ids are known.
  std::optional<ffi::CosmeticResources> GetCosmeticResources(
      const GURL& url) const;

  std::vector<std::string> GetHiddenClassIdSelectors(
      const std::vector<std::string>& classes,
      const std::vector<std::string>& ids,
      const std::vector<std::string>& exceptions) const;

  // Owns an engine. Public only for the helpers that build it in the
  // background.
  struct EngineBox;

 private:
  friend class base::NoDestructor<AdblockService>;

  AdblockService();
  ~AdblockService();

  void Start();
  void OnCachedEngineLoaded(std::unique_ptr<EngineBox> engine,
                            bool cache_is_fresh);
  void MaybeUpdateLists();
  void DownloadNextList();
  void OnListDownloaded(std::optional<std::string> body);
  void OnEngineBuilt(std::unique_ptr<EngineBox> engine);

  base::FilePath dir_;
  std::unique_ptr<EngineBox> engine_;

  // List download in progress: the index of the list in kFilterLists and
  // the lists downloaded so far.
  bool updating_ = false;
  size_t next_list_ = 0;
  std::vector<std::string> downloaded_;
  std::unique_ptr<network::SimpleURLLoader> loader_;

  base::RepeatingTimer update_timer_;

  SEQUENCE_CHECKER(sequence_checker_);
  base::WeakPtrFactory<AdblockService> weak_factory_{this};
};

}  // namespace elvind::adblock

#endif  // ELVIND_ADBLOCK_ADBLOCK_SERVICE_H_

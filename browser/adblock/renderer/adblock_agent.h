// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Runs the scriptlets of the filter lists in a frame (ADR 9). Created for
// every frame by ChromeContentRendererClient::RenderFrameCreated; the
// browser sends the scriptlets just before a navigation commits, and
// ChromeContentRendererClient::RunScriptsAtDocumentStart runs them when the
// document element exists, before the page's own scripts.

#ifndef ELVIND_ADBLOCK_RENDERER_ADBLOCK_AGENT_H_
#define ELVIND_ADBLOCK_RENDERER_ADBLOCK_AGENT_H_

#include <string>

#include "content/public/renderer/render_frame_observer.h"
#include "content/public/renderer/render_frame_observer_tracker.h"
#include "elvind/adblock/mojom/adblock_agent.mojom.h"
#include "mojo/public/cpp/bindings/associated_receiver.h"
#include "mojo/public/cpp/bindings/pending_associated_receiver.h"
#include "url/gurl.h"

namespace elvind::adblock {

class AdblockAgent : public content::RenderFrameObserver,
                     public content::RenderFrameObserverTracker<AdblockAgent>,
                     public mojom::AdblockAgent {
 public:
  explicit AdblockAgent(content::RenderFrame* render_frame);

  // Runs the scriptlets waiting for the document of `render_frame`.
  static void RunScriptsAtDocumentStart(content::RenderFrame* render_frame);
  AdblockAgent(const AdblockAgent&) = delete;
  AdblockAgent& operator=(const AdblockAgent&) = delete;

  // mojom::AdblockAgent:
  void SetScriptlets(const GURL& url, const std::string& script) override;

 private:
  ~AdblockAgent() override;

  void RunPendingScriptlets();

  // content::RenderFrameObserver:
  void OnDestruct() override;

  void Bind(mojo::PendingAssociatedReceiver<mojom::AdblockAgent> receiver);

  // The scriptlets for the next document, if it is at `pending_url_`.
  GURL pending_url_;
  std::string pending_script_;

  mojo::AssociatedReceiver<mojom::AdblockAgent> receiver_{this};
};

}  // namespace elvind::adblock

#endif  // ELVIND_ADBLOCK_RENDERER_ADBLOCK_AGENT_H_

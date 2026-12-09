// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/adblock/renderer/adblock_agent.h"

#include <utility>

#include "base/functional/bind.h"
#include "content/public/renderer/render_frame.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_registry.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/platform/web_url.h"
#include "third_party/blink/public/web/web_document.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "third_party/blink/public/web/web_script_source.h"

namespace elvind::adblock {

AdblockAgent::AdblockAgent(content::RenderFrame* render_frame)
    : content::RenderFrameObserver(render_frame),
      content::RenderFrameObserverTracker<AdblockAgent>(render_frame) {
  render_frame->GetAssociatedInterfaceRegistry()
      ->AddInterface<mojom::AdblockAgent>(base::BindRepeating(
          &AdblockAgent::Bind, base::Unretained(this)));
}

AdblockAgent::~AdblockAgent() = default;

void AdblockAgent::Bind(
    mojo::PendingAssociatedReceiver<mojom::AdblockAgent> receiver) {
  receiver_.reset();
  receiver_.Bind(std::move(receiver));
}

void AdblockAgent::SetScriptlets(const GURL& url, const std::string& script) {
  pending_url_ = url;
  pending_script_ = script;
}

// static
void AdblockAgent::RunScriptsAtDocumentStart(
    content::RenderFrame* render_frame) {
  if (AdblockAgent* agent = Get(render_frame)) {
    agent->RunPendingScriptlets();
  }
}

void AdblockAgent::RunPendingScriptlets() {
  if (pending_script_.empty()) {
    return;
  }
  blink::WebLocalFrame* frame = render_frame()->GetWebFrame();
  if (GURL(frame->GetDocument().Url()) != pending_url_) {
    // The initial empty document, or another navigation won.
    return;
  }
  std::string script = std::move(pending_script_);
  pending_script_.clear();
  pending_url_ = GURL();
  // uBlock's scriptlets read their settings from `scriptletGlobals`.
  frame->ExecuteScript(blink::WebScriptSource(blink::WebString::FromUtf8(
      "(function() {\nconst scriptletGlobals = {};\n" + script + "\n})();")));
}

void AdblockAgent::OnDestruct() {
  delete this;
}

}  // namespace elvind::adblock

// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/adblock/renderer/adblock_agent.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/no_destructor.h"
#include "base/unguessable_token.h"
#include "content/public/renderer/render_frame.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_registry.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/platform/web_url.h"
#include "third_party/blink/public/web/web_document.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "third_party/blink/public/web/web_script_source.h"

namespace elvind::adblock {

namespace {

// The names of `region`. The same lists come again with every page: they are
// mapped once per process, until other ones come.
scoped_refptr<blink::ElvindHiddenNames> OpenNames(
    const base::ReadOnlySharedMemoryRegion& region) {
  struct Last {
    base::UnguessableToken id;
    scoped_refptr<blink::ElvindHiddenNames> names;
  };
  static base::NoDestructor<Last> last;
  if (!region.IsValid()) {
    return nullptr;
  }
  if (!last->names || last->id != region.GetGUID()) {
    last->id = region.GetGUID();
    last->names = blink::ElvindHiddenNames::Open(region);
  }
  return last->names;
}

}  // namespace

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

void AdblockAgent::SetHiddenNames(const GURL& url,
                                  base::ReadOnlySharedMemoryRegion names,
                                  const std::vector<std::string>& exceptions) {
  pending_names_url_ = url;
  pending_names_ = OpenNames(names);
  pending_exceptions_ = exceptions;
}

// static
void AdblockAgent::RunScriptsAtDocumentStart(
    content::RenderFrame* render_frame) {
  if (AdblockAgent* agent = Get(render_frame)) {
    agent->HidePendingNames();
    agent->RunPendingScriptlets();
  }
}

void AdblockAgent::HidePendingNames() {
  if (!pending_names_) {
    return;
  }
  blink::WebDocument document = render_frame()->GetWebFrame()->GetDocument();
  if (GURL(document.Url()) != pending_names_url_) {
    return;
  }
  document.HideElvindNames(std::move(pending_names_), pending_exceptions_);
  pending_names_ = nullptr;
  pending_names_url_ = GURL();
  pending_exceptions_.clear();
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

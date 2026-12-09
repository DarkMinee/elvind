// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/adblock/adblock_url_loader_factory.h"

#include <string_view>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/scoped_refptr.h"
#include "chrome/browser/profiles/profile.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "elvind/adblock/adblock_prefs.h"
#include "elvind/adblock/adblock_service.h"
#include "elvind/adblock/adblock_tab_helper.h"
#include "mojo/public/cpp/system/data_pipe.h"
#include "net/base/net_errors.h"
#include "net/http/http_response_headers.h"
#include "net/http/http_util.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/mojom/fetch_api.mojom-shared.h"
#include "services/network/public/mojom/url_loader.mojom.h"
#include "services/network/public/mojom/url_response_head.mojom.h"

namespace elvind::adblock {

namespace {

using network::mojom::RequestDestination;

// The request type names of the filter syntax.
std::string_view RequestType(const network::ResourceRequest& request) {
  switch (request.destination) {
    case RequestDestination::kScript:
    case RequestDestination::kWorker:
    case RequestDestination::kSharedWorker:
    case RequestDestination::kServiceWorker:
    case RequestDestination::kAudioWorklet:
    case RequestDestination::kPaintWorklet:
      return "script";
    case RequestDestination::kStyle:
    case RequestDestination::kXslt:
      return "stylesheet";
    case RequestDestination::kImage:
      return "image";
    case RequestDestination::kFont:
      return "font";
    case RequestDestination::kAudio:
    case RequestDestination::kVideo:
    case RequestDestination::kTrack:
      return "media";
    case RequestDestination::kFrame:
    case RequestDestination::kIframe:
    case RequestDestination::kFencedframe:
      return "sub_frame";
    case RequestDestination::kObject:
    case RequestDestination::kEmbed:
      return "object";
    case RequestDestination::kDocument:
      return "document";
    case RequestDestination::kReport:
      return "csp_report";
    case RequestDestination::kEmpty:
      // fetch(), XMLHttpRequest and navigator.sendBeacon().
      return request.keepalive ? "ping" : "xmlhttprequest";
    default:
      return "other";
  }
}

// Answers a blocked frame with an empty page, so that the ad's place shows
// nothing instead of an error page.
void RespondWithEmptyPage(
    mojo::PendingRemote<network::mojom::URLLoaderClient> pending_client) {
  mojo::Remote<network::mojom::URLLoaderClient> client(
      std::move(pending_client));
  mojo::ScopedDataPipeProducerHandle producer;
  mojo::ScopedDataPipeConsumerHandle consumer;
  if (mojo::CreateDataPipe(nullptr, producer, consumer) != MOJO_RESULT_OK) {
    client->OnComplete(
        network::URLLoaderCompletionStatus(net::ERR_BLOCKED_BY_CLIENT));
    return;
  }
  auto head = network::mojom::URLResponseHead::New();
  head->headers = base::MakeRefCounted<net::HttpResponseHeaders>(
      net::HttpUtil::AssembleRawHeaders(
          "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n"));
  head->mime_type = "text/html";
  head->charset = "utf-8";
  client->OnReceiveResponse(std::move(head), std::move(consumer),
                            std::nullopt);
  producer.reset();
  network::URLLoaderCompletionStatus status(net::OK);
  client->OnComplete(status);
}

}  // namespace

AdblockURLLoaderFactory::AdblockURLLoaderFactory(
    mojo::PendingReceiver<network::mojom::URLLoaderFactory> receiver,
    mojo::PendingRemote<network::mojom::URLLoaderFactory> target,
    base::WeakPtr<Profile> profile,
    content::GlobalRenderFrameHostId frame_id,
    bool is_navigation,
    const url::Origin& request_initiator,
    base::SelfDeletingPassKey pass_key)
    : network::SelfDeletingURLLoaderFactory(std::move(receiver), pass_key),
      profile_(std::move(profile)),
      frame_id_(frame_id),
      is_navigation_(is_navigation),
      request_initiator_(request_initiator) {
  target_.Bind(std::move(target));
  target_.set_disconnect_handler(
      base::BindOnce(&AdblockURLLoaderFactory::OnTargetDisconnected,
                     base::Unretained(this)));
}

AdblockURLLoaderFactory::~AdblockURLLoaderFactory() = default;

// static
void AdblockURLLoaderFactory::MaybeProxy(
    content::BrowserContext* browser_context,
    content::RenderFrameHost* frame,
    content::ContentBrowserClient::URLLoaderFactoryType type,
    const url::Origin& request_initiator,
    network::URLLoaderFactoryBuilder& factory_builder) {
  using FactoryType = content::ContentBrowserClient::URLLoaderFactoryType;
  bool is_navigation = type == FactoryType::kNavigation;
  if (is_navigation) {
    // Only frames inside a page: the page itself is never blocked.
    if (!frame || !frame->GetParentOrOuterDocument()) {
      return;
    }
  } else if (type != FactoryType::kDocumentSubResource &&
             type != FactoryType::kWorkerSubResource &&
             type != FactoryType::kServiceWorkerSubResource &&
             type != FactoryType::kServiceWorkerScript) {
    return;
  }
  Profile* profile = Profile::FromBrowserContext(browser_context);
  if (!profile) {
    return;
  }
  // Loads the engine, if nothing did yet.
  AdblockService::Get();

  auto [receiver, remote] = factory_builder.Append();
  base::MakeSelfDeleting<AdblockURLLoaderFactory>(
      std::move(receiver), std::move(remote), profile->GetWeakPtr(),
      frame ? frame->GetGlobalId() : content::GlobalRenderFrameHostId(),
      is_navigation, request_initiator);
}

bool AdblockURLLoaderFactory::ShouldBlock(
    const network::ResourceRequest& request) const {
  if (!profile_ || !request.url.SchemeIsHTTPOrHTTPS()) {
    return false;
  }
  // The page the request belongs to: the top page of the frame, else the
  // origin that started the request (workers).
  GURL page_url;
  content::RenderFrameHost* frame = content::RenderFrameHost::FromID(frame_id_);
  if (frame) {
    page_url = frame->GetOutermostMainFrame()->GetLastCommittedURL();
  } else if (request.request_initiator) {
    page_url = request.request_initiator->GetURL();
  } else {
    page_url = request_initiator_.GetURL();
  }
  if (!page_url.SchemeIsHTTPOrHTTPS() ||
      !IsBlockingEnabledFor(profile_->GetPrefs(), page_url)) {
    return false;
  }
  std::string_view type = is_navigation_ ? "sub_frame" : RequestType(request);
  return AdblockService::Get()->ShouldBlock(request.url, page_url, type);
}

void AdblockURLLoaderFactory::CreateLoaderAndStart(
    mojo::PendingReceiver<network::mojom::URLLoader> loader,
    int32_t request_id,
    uint32_t options,
    const network::ResourceRequest& request,
    mojo::PendingRemote<network::mojom::URLLoaderClient> client,
    const net::MutableNetworkTrafficAnnotationTag& traffic_annotation) {
  if (ShouldBlock(request)) {
    if (content::RenderFrameHost* frame =
            content::RenderFrameHost::FromID(frame_id_)) {
      if (auto* helper = AdblockTabHelper::FromWebContents(
              content::WebContents::FromRenderFrameHost(frame))) {
        helper->OnRequestBlocked();
      }
    }
    if (is_navigation_) {
      RespondWithEmptyPage(std::move(client));
    } else {
      mojo::Remote<network::mojom::URLLoaderClient>(std::move(client))
          ->OnComplete(
              network::URLLoaderCompletionStatus(net::ERR_BLOCKED_BY_CLIENT));
    }
    return;
  }
  target_->CreateLoaderAndStart(std::move(loader), request_id, options,
                                request, std::move(client), traffic_annotation);
}

void AdblockURLLoaderFactory::OnTargetDisconnected() {
  DisconnectReceiversAndDestroy();
}

}  // namespace elvind::adblock

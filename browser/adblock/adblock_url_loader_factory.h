// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Sits between a page and the network and drops the requests that the
// filter lists block (ADR 9). Installed by
// ChromeContentBrowserClient::WillCreateURLLoaderFactory.

#ifndef ELVIND_ADBLOCK_ADBLOCK_URL_LOADER_FACTORY_H_
#define ELVIND_ADBLOCK_ADBLOCK_URL_LOADER_FACTORY_H_

#include <string>

#include "base/memory/weak_ptr.h"
#include "content/public/browser/content_browser_client.h"
#include "content/public/browser/global_routing_id.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "services/network/public/cpp/self_deleting_url_loader_factory.h"
#include "services/network/public/cpp/url_loader_factory_builder.h"
#include "services/network/public/mojom/url_loader_factory.mojom.h"
#include "url/origin.h"

class Profile;

namespace content {
class BrowserContext;
class RenderFrameHost;
}  // namespace content

namespace elvind::adblock {

class AdblockURLLoaderFactory : public network::SelfDeletingURLLoaderFactory {
 public:
  AdblockURLLoaderFactory(
      mojo::PendingReceiver<network::mojom::URLLoaderFactory> receiver,
      mojo::PendingRemote<network::mojom::URLLoaderFactory> target,
      base::WeakPtr<Profile> profile,
      content::GlobalRenderFrameHostId frame_id,
      bool is_navigation,
      const url::Origin& request_initiator,
      base::SelfDeletingPassKey pass_key);
  AdblockURLLoaderFactory(const AdblockURLLoaderFactory&) = delete;
  AdblockURLLoaderFactory& operator=(const AdblockURLLoaderFactory&) = delete;

  static void MaybeProxy(
      content::BrowserContext* browser_context,
      content::RenderFrameHost* frame,
      content::ContentBrowserClient::URLLoaderFactoryType type,
      const url::Origin& request_initiator,
      network::URLLoaderFactoryBuilder& factory_builder);

  // network::mojom::URLLoaderFactory:
  void CreateLoaderAndStart(
      mojo::PendingReceiver<network::mojom::URLLoader> loader,
      int32_t request_id,
      uint32_t options,
      const network::ResourceRequest& request,
      mojo::PendingRemote<network::mojom::URLLoaderClient> client,
      const net::MutableNetworkTrafficAnnotationTag& traffic_annotation)
      override;

 private:
  ~AdblockURLLoaderFactory() override;

  // `redirect`: see AdblockService::ShouldBlock.
  bool ShouldBlock(const network::ResourceRequest& request,
                   std::string* redirect) const;
  void OnTargetDisconnected();

  mojo::Remote<network::mojom::URLLoaderFactory> target_;
  base::WeakPtr<Profile> profile_;
  const content::GlobalRenderFrameHostId frame_id_;
  const bool is_navigation_;
  const url::Origin request_initiator_;
};

}  // namespace elvind::adblock

#endif  // ELVIND_ADBLOCK_ADBLOCK_URL_LOADER_FACTORY_H_

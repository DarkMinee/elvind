# 8. De-Google

Date: 2026-12-08. Status: accepted; stages 1, 2 and 3 done.

## Context

Chromium is built by Google and several of its services talk to Google's
servers. Many of them only work with Google API keys, which Elvind does not
have and will not ask for, so in an Elvind build they stay silent. Others work
without a key and send requests to Google by default. Elvind should not send
anything to Google unless the person chooses a Google service.

ungoogled-chromium (https://github.com/ungoogled-software/ungoogled-chromium)
removes Google from Chromium with a set of patches, a domain substitution and
build flags; Helium and other browsers build on it. It publishes a tag for
each Chromium version, including ours.

## Inventory

| Service | Talks to Google in Elvind? | Decision |
|---|---|---|
| Default search engine | Google was the default | DuckDuckGo; Google stays a choice |
| Translate | When a page is translated | Off |
| Safe Browsing | No: needs an API key | Code kept (David, 2026-12-08); harmful sites are blocked by the uBlock "Badware risks" list of the ad blocker (ADR 9) |
| Sign-in and sync | No: needs an API key | Removed (ungoogled `disable-gaia`); sync is ADR 7 |
| Component updater | `update.googleapis.com` | Only Widevine, certificate data (CRLSet, PKI metadata), Safe Browsing file types, SSL error help, hyphenation |
| Widevine (DRM: Netflix, Spotify, Disney+…) | Downloaded through the component updater | Kept (David) |
| Chrome Web Store, extension updates | `chromewebstore.google.com`, `clients2.google.com` | Kept, updates automatic (David) |
| Spellcheck dictionaries | Downloaded from Google the first time | Kept for now (files only, no text sent); our own host later |
| Push messages (GCM) | When a site uses web push | Removed (David): notifications of sites open in a tab still work |
| AI features (Gemini, AI Mode, Lens, Help me write) | Need Google | Removed (ungoogled `disable-ai`, Elvind's list) |
| Variations, metrics, crash reports, RLZ, domain reliability, WebRTC logs, network time, privacy sandbox | Some | Removed (ungoogled patches and flags) |
| Anything left in the code | Possibly | Domain substitution: the addresses do not exist and are blocked |

## Decision

Stages 1 and 2 (Elvind's own patches, kept): DuckDuckGo as default
(`default-search-duckduckgo`), translate offer off (`translate-off-by-default`),
sign-in off (`signin-off-by-default`), "You and Google" is "Profile", no
"AI in Chrome" page (`settings-no-ai-page`), a list of features turned off at
startup in `browser/degoogle/disabled_features.h` (`degoogle-disabled-features`).

Stage 3: ungoogled-chromium, at the tag matching `CHROMIUM_VERSION`.

- Its "core" patches, in `patches/ungoogled-chromium/` (BSD license in that
  folder), applied before Elvind's. Not taken: the ones that remove Safe
  Browsing (and the preference cleanups that depend on them), the one that
  removes Google from the search engines, `disable-webstore-urls`, the one for
  pruned binaries (we do not prune), and the "extra" patches (options in
  chrome://flags; some may come later). Adapted, with a `# Elvind:` line at
  the top: `0005-disable-default-extensions` (installing from the Web Store
  kept) and `block-requests` (component updates and spellcheck dictionaries
  kept). Of the Windows patches only `windows-disable-rlz`; the others fix
  their own toolchain.
- Domain substitution (`scripts/substitute-domains.py`, their rules and file
  list): google.com becomes 9oo91e.qjz9zk and so on in the browser's own code,
  and `block-trk-and-subdomains` blocks those names. Web pages are not
  affected. The files in `patches/domain-substitution-keep.list` keep the
  real addresses: Google search, Web Store and extension updates, component
  updates, Safe Browsing.
- `elvind/component-updater-allowlist.patch`: only the components above;
  `--enable-features=ElvindAllComponentUpdates` registers all of them.
- Build flags in `scripts/build.ps1`, as in their `flags.gn`: no Google API
  keys, no field trial config, no remoting, no reporting, no hangout services
  extension; Widevine on. Not taken: `safe_browsing_mode=0` and the mDNS and
  service discovery flags (casting to devices on the network keeps working).
- Not done: their pruning of prebuilt binaries (it would require rebuilding
  the build tools).

## Consequences

- At each Chromium update: move to the matching ungoogled-chromium tag,
  copy the same patches and lists again, redo the two adaptations.
- The domain substitution changes about 17,000 files: the first build after
  it rebuilds almost all of Chromium. `apply-patches.ps1` leaves those files
  as they are between runs (only the ones patches change are redone).
- Lost on purpose: web push when the site is closed, Google sign-in and sync,
  page translation, Google's AI features.
- Safe Browsing needs a Google API key, which Elvind does not have: its code
  is kept but it gives no warnings yet. To decide with the ad blocker.
- Checked on 2026-12-09 with a new profile and a net log: with only the new
  tab page open, the browser itself contacts update.googleapis.com
  (component updates) and the Widevine download host, nothing else of
  Google's. Widevine installs and pages can use it; uBlock Origin Lite installs
  from the Chrome Web Store with its Google update URL.
- Not de-Google but found while testing: Elvind was built without
  `proprietary_codecs`, so H.264 and AAC did not play. Turned on in
  `scripts/build.ps1` (David, 2026-12-09), with H.265 on GPUs that support it,
  as in Chrome, Brave and ungoogled-chromium for Windows.

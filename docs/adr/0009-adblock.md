# 9. Ad and tracker blocking

Date: 2026-12-09. Status: accepted; built and tested.

## Context

Elvind should block ads and trackers on its own, without an extension: an
extension under Manifest V3 cannot use the full filter lists that uBlock
Origin used, and the blocker should work from the first start.

Options looked at:

- Brave's engine, adblock-rust (https://github.com/brave/adblock-rust, MPL
  2.0 like Elvind): reads the Adblock Plus / uBlock Origin filter syntax,
  network and cosmetic (element hiding) rules; used by Brave on hundreds of
  millions of installs.
- Chromium's own subresource filter: only network rules in its own format,
  no element hiding.
- Bundling uBlock Origin: Manifest V2 is gone from Chromium.

## Decision

adblock-rust 0.13.5 in the browser process (David, 2026-12-09).

- **Crates.** adblock and the 11 crates it needs that Chromium does not have
  are added to `third_party/rust/chromium_crates_io`
  (`patches/elvind/adblock-rust-crates.patch`: Cargo.toml, Cargo.lock,
  gnrt_config.toml and the GN rules written by `tools/crates/run_gnrt.py gen`).
  Their sources are listed with their sha256 in `rust-crates.txt` and
  downloaded by `scripts/fetch-rust-crates.py` during `apply-patches.ps1`.
  The `single-thread` and `embedded-domain-resolver` features are off: the
  registrable domain comes from Chromium's own list
  (`net::registry_controlled_domains`).
- **Engine** (`browser/adblock`): `rs/lib.rs` is a cxx bridge to the engine;
  `AdblockService` loads the engine saved on disk at startup, downloads the
  filter lists every 24 hours (checked every hour) and rebuilds it on a
  worker thread. Lists: EasyList, EasyPrivacy, EasyList Italy, uBlock
  filters, uBlock privacy, uBlock "Badware risks" (sites known for scams
  and malware, in place of Google Safe Browsing, ADR 8), uBlock quick fixes,
  uBlock unbreak; the uBlock lists may use trusted scriptlets. They are kept
  in the user data folder (`Elvind Adblock/`); if a download fails, the last
  copy is used.
- **Custom lists and rules.** Settings has a field for the addresses of more
  lists (one per line, at most 20) and one for the user's own rules. They
  are Local State prefs (`elvind.adblock.custom_lists`,
  `elvind.adblock.custom_rules`), shared by all profiles like the engine;
  saving the lists downloads them all again, saving the rules rebuilds the
  engine from the copies on disk.
- **Cookie notices.** "Hide cookie notices" (`elvind.adblock.hide_cookie_notices`
  in Local State, off by default; in the shield and in Settings) adds EasyList
  Cookie and uBlock Cookie Notices; the Aggressive level always has them.
  Elvind never answers a notice: from these two lists it drops every scriptlet
  (`##+js(...)`), because on many sites they press "Accept" or store the
  consent, and keeps the rules that hide and block. A notice that only a
  scriptlet would close therefore stays. From the other lists it drops the
  scriptlets that click a consent button. For a few sites Elvind has rules of
  its own (`kCookieNoticeRules`).
- **Scriptlets and redirect resources.** uBlock Origin's scriptlets
  (`##+js(...)`) and the harmless files of its `$redirect` rules are built
  from the uBlock release in `ublock-origin.txt` (tag and sha256) by
  `scripts/fetch-ublock-resources.py` during `apply-patches.ps1`, into
  `third_party/elvind_adblock_resources/`. The extraction
  (`scripts/build-adblock-resources.py`) only reads uBlock's sources as
  text: it cuts out the functions registered with `registerScriptlet` and
  never runs uBlock's code. The build copies the result next to Elvind as
  `elvind_adblock_resources.json` with uBlock's license
  (`elvind_adblock_LICENSE.txt`, GPL-3.0): a separate data file, as Brave
  ships it, not part of Elvind's MPL code.
  - Scriptlets run in the page's main world before its scripts: the browser
    sends them to `AdblockAgent` (`browser/adblock/renderer`, a frame
    observer in every renderer frame) when the navigation is ready to
    commit, and the agent runs them when the document starts
    (`RunScriptsAtDocumentStart`, as extensions do).
  - A blocked request with a `$redirect` rule is answered with the resource
    (for example an empty script or a 1×1 image) instead of an error.
- **Network blocking.** A URL loader factory placed in front of every
  frame's requests (`WillCreateURLLoaderFactory`): blocked requests end with
  `ERR_BLOCKED_BY_CLIENT`, blocked frames get an empty page.
- **Element hiding.** After each navigation a style sheet with the site's
  selectors is added in an isolated world; the generic selectors are matched
  against the classes and ids found in the page. `:style(...)` rules, which
  for example let a page scroll again, are added as they are if they are
  plain CSS.
  They are read when the page has arrived, so the empty box of a blocked ad
  can stay in sight until then. With `ElvindEarlyGenericHiding` (off until it
  has been measured) the tab's page is also read while it arrives, at
  most five times in a little more than a second and 3000 elements at a time,
  because every look takes time from the page. Boxes found then are hidden at
  once, the others when the page has arrived.
- **Shield.** At the far right of the toolbar, before the menu, with a bar
  that keeps it apart from the extensions. Outline only, in the "Elio"
  gradient (violet #8B5CF6 to peach #FFA985); grey and crossed out when
  blocking is off for the site. A click opens a panel with the site, a
  switch for blocking on the site and the number of blocked items; right
  click: "Hide from toolbar".
- **Padlock.** The site information panel has a row with the shield, the
  number of blocked items and a switch for blocking on the site.
- **Settings** (Privacy and security): blocking on or off, show the shield
  (on by default; blocking goes on when it is hidden), show the number of
  blocked items on the shield (off by default), the sites where blocking is
  off, the additional lists and the user's rules.

## Consequences

- Elvind downloads the filter lists from easylist.to, easylist-downloads.adblockplus.org
  and the uBlock Origin repository on GitHub once a day, and the lists the
  user added.
- Updating uBlock's resources means changing `ublock-origin.txt`; if uBlock
  changes how it registers scriptlets, `build-adblock-resources.py` stops
  with an error instead of producing broken resources.
- Updating adblock-rust means updating `rust-crates.txt` and regenerating the
  patch with gnrt.
- Not yet: uBlock's procedural cosmetic filters (`:has-text()`,
  `:upward()`…), which adblock-rust returns separately; Elvind applies only
  those that are plain CSS; scriptlets marked for uBlock's isolated world run in the main
  world. Badware risks blocks harmful sites only while ad blocking is on
  for them; it is not a full replacement for Safe Browsing.

# 9. Ad and tracker blocking

Date: 2026-12-09. Status: accepted; built, being tested.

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
  filters, uBlock privacy, uBlock unbreak. They are kept in the profile
  folder (`Elvind Adblock/`); if a download fails, the last copy is used.
- **Network blocking.** A URL loader factory placed in front of every
  frame's requests (`WillCreateURLLoaderFactory`): blocked requests end with
  `ERR_BLOCKED_BY_CLIENT`, blocked frames get an empty page.
- **Element hiding.** After each navigation a style sheet with the site's
  selectors is added in an isolated world; the generic selectors are matched
  against the classes and ids found in the page.
- **Shield.** At the far right of the toolbar, before the menu, with a bar
  that keeps it apart from the extensions. Outline only, in the "Elio"
  gradient (violet #8B5CF6 to peach #FFA985); grey and crossed out when
  blocking is off for the site. A click opens a panel with the site, a
  switch for blocking on the site and the number of blocked items; right
  click: "Hide from toolbar".
- **Settings** (Privacy and security): blocking on or off, show the shield
  (on by default; blocking goes on when it is hidden), show the number of
  blocked items on the shield (off by default), the sites where blocking is
  off.

## Consequences

- Elvind downloads the filter lists from easylist.to, easylist-downloads.adblockplus.org
  and the uBlock Origin repository on GitHub once a day.
- Updating adblock-rust means updating `rust-crates.txt` and regenerating the
  patch with gnrt.
- Not yet: scriptlet injection (`+js(...)`), the redirect resources of uBlock
  (`$redirect`), per-site rules in the padlock menu, custom lists. Safe
  Browsing (ADR 8) still has no non-Google provider: a malware list such as
  uBlock "Badware risks" could be added to the blocker later.

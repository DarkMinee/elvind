# 1. Build Elvind as a Chromium fork, Brave style

- Status: accepted
- Date: 2026-12-07

## Context

Elvind must run on Windows first, then Android, and later Linux, macOS and iOS,
without dead ends. It must stay as fast as Brave while making animations its
main feature.

## Options considered

- **Electron:** fast to prototype, but does not run on Android or iOS, adds a
  Node.js runtime and supports only part of the Chrome extension APIs.
- **CEF:** good control, but no Android or iOS either.
- **Tauri:** uses a different system engine on each OS; multiple webviews are
  still behind an unstable flag.
- **Servo:** promising, but web compatibility and the embedding API are not
  ready for daily use.
- **Chromium fork:** same engine and speed as Chrome and Brave, Android from the
  same code, all Chrome Web Store extensions, animations on the GPU compositor.

## Decision

Fork Chromium the way brave-core does: our code lives in this repository, and
Chromium is changed only through small patches at hook points. Chromium itself
is downloaded by scripts at the version pinned in `CHROMIUM_VERSION`.

On iOS, Apple requires WebKit, so iOS will be a separate app that shares design
and motion tokens but not this code.

## Consequences

- C++ code (Java/Kotlin on Android), a build machine with at least 100 GB free
  and 16 GB of RAM or more recommended, and first builds that take hours.
- Every new Chromium release (about every four weeks) means rebasing our
  patches, so patches must stay few and small.

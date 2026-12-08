# browser/

Elvind's own browser code (C++). `scripts/apply-patches.ps1` links this folder
into the Chromium tree as `chromium/src/elvind`, so it is built together with
Chromium and included as `elvind/...`.

- `importer/`: import from browsers built on Chromium (ADR 6).

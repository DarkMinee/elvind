# browser/

Elvind's own browser code (C++). `scripts/apply-patches.ps1` copies this folder
into the Chromium tree as `chromium/src/elvind`, so it is built together with
Chromium and included as `elvind/...`. Edit the files here: the copy is
overwritten at every run.

- `adblock/`: ad and tracker blocking with adblock-rust (ADR 9): the engine
  (`rs/`, a cxx bridge), filter lists, network and element blocking, the
  scriptlets run in each page (`renderer/`, `mojom/`), the shield in the
  toolbar and the switch in the padlock panel (`ui/`).
- `degoogle/`: features turned off at startup (ADR 8).
- `importer/`: import from browsers built on Chromium (ADR 6).
- `tabs/`: tab appearance settings (width, close button, icon, title,
  corner radius).
- `toolbar/`: address bar width (normal and while in use) and corner radius;
  icon corner radius.

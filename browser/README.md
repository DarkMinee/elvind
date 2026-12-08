# browser/

Elvind's own browser code (C++). `scripts/apply-patches.ps1` copies this folder
into the Chromium tree as `chromium/src/elvind`, so it is built together with
Chromium and included as `elvind/...`. Edit the files here: the copy is
overwritten at every run.

- `degoogle/`: features turned off at startup (ADR 8).
- `importer/`: import from browsers built on Chromium (ADR 6).
- `tabs/`: tab appearance settings (width, close button, icon, title,
  corner radius).
- `toolbar/`: address bar width (normal and while in use) and corner radius;
  icon corner radius.

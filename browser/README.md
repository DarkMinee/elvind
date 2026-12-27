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
- `motion/`: the motion system (ADR 10): the tokens (durations, curves,
  springs, the Elio colours) and `ShouldAnimate()` (feature `ElvindMotion`
  and Windows "Show animations"), used by Views. The pages of the browser use the same values from
  `elvind_motion.ts` (`patches/elvind/motion-webui-tokens.patch`);
  `scripts/check-motion-tokens.py` checks that the two agree. `flight.h`:
  the small objects that fly over the window (download comet, bookmark
  star); `widget_motion.h`: small windows that unroll (permission box) or
fall as a drop (tab preview), and the incognito mist.
- `startup/`: "Start Elvind with Windows" (ADR 15).
- `containers/`: tabs with their own cookies and site data (ADR 16).
- `tabs/`: tab appearance settings (width, close button, icon, title,
  corner radius); how a tab arrives and leaves (ADR 10).
- `toolbar/`: address bar width (normal and while in use) and corner radius;
  icon corner radius; the loading line under the address bar and the
  ring of the download icon (ADR 10).

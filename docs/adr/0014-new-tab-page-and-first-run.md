# ADR 14: New tab page and first run

Status: new tab page accepted (David, 2026-12-09) and built; first run
proposed (preview of 2026-12-18), waiting for David's approval.

## Context

Until now Elvind showed Chromium's new tab page for third-party search
engines: a grey page with the most visited sites. David chose Elvind's own
page on 2026-12-09, from the previews "Elvind: sfondi nuova scheda", "Elvind:
altri sfondi" and "Elvind: notte e giorno":

- background **Aurora** ("Aurora boreale", curtains of light that sway) by
  default, or **Seta** (ribbons of hundreds of fine threads that float and
  lean towards the mouse);
- each one has a **night** version (dark theme) and a **day** version (light
  theme), following the theme of the browser;
- the name "elvind" comes in letter by letter; the search box comes in with
  **"Condensa"** (from a large, transparent blur to sharp, ~1.1 s); the
  shortcuts rise one after the other;
- at the first run the user chooses the theme: Automatic (follows Windows,
  night or day), Light, Dark, or Custom = one of the four backgrounds, fixed.

## Decision

### New tab page

- It is always Elvind's page, whatever the search engine (no Google page, no
  page of the search engine): `chrome://new-tab-page-third-party`, rewritten.
  Incognito keeps its own page ("Nebbia", ADR 10).
- Prefs (`elvind/ntp/ntp_prefs.h`), in Settings > Appearance under the theme:
  - `elvind.ntp.background`: 0 Aurora (default), 1 Seta;
  - `elvind.ntp.variant`: 0 follows the theme (default), 1 always night,
    2 always day;
  - `elvind.ntp.show_shortcuts`: the most visited sites under the search box
    (on by default), one row, up to 8.
  The open page follows changes at once (the handler watches the prefs).
- The search box opens what is typed in the same tab, as the address bar
  would: a web address, or a search with the default search engine, whose
  name it shows ("Cerca con DuckDuckGo o digita un URL"). The cursor still
  starts in the address bar (ADR 10).
- The name uses Sora (SIL Open Font License 1.1), the font of the previews,
  inside the page (no request to a font server).
- Motion is off with Windows' reduced motion; nothing moves while the tab is
  hidden. A theme from the Web Store with its own picture replaces the
  background.
- Lighter versions for weak computers come later (David, 2026-12-11).

### First run (proposed)

Preview: "Elvind: primo avvio". Six short steps in one tab
(`elvind://welcome`) over the new tab page background, which changes live
with the theme choices:

1. Welcome: the name and its story.
2. Import from another browser (the browsers found, what to bring).
3. Theme (Automatic / Light / Dark / Custom with the four backgrounds) and
   new tab background (Aurora / Seta).
4. Search engine and shield level (Standard / Aggressive).
5. Sync: link with the 24 words, start here, or later (only once sync is in
   the browser, ADR 7).
6. Done: summary, "use Elvind as default browser", then the tab turns into
   the new tab page.

The step that ends slides away and fades (the wind takes it away); the next
comes "A fuoco" (ADR 10). Skipping keeps the defaults. It shows once; Settings
> Appearance gets "Rifai la configurazione iniziale".

## Consequences

- Patches `ntp-*` in `patches/elvind/` (search, prefs, handler, page,
  settings, texts in it, es, fr, de, pt-BR).
- The page needs a build on Windows and a check against the previews in the
  real browser before it is called done (David's method, ADR 10).

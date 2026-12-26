# ADR 14: New tab page and first run

Status: new tab page accepted (David, 2026-12-09) and written; first run
proposed (preview of 2026-12-18) and written as in the preview, waiting for
David's approval. Both still to be built and checked in the real browser.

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

Preview: "Elvind: primo avvio". Short steps shown by the new tab page itself
(no page of its own), in a glass card over its background, which changes live
with the theme choices, until they are over (`elvind.welcome.done`):

1. Welcome: the name and its story.
2. Import from another browser (the browsers found, what to bring).
3. Theme (Automatic / Light / Dark / Custom with the four backgrounds) and
   new tab background (Aurora / Seta).
4. Search engine and shield level (Standard / Aggressive).
5. Done: password manager extensions to install (Bitwarden, Proton Pass,
   1Password, Dashlane, KeePassXC: tiles with a coloured letter, any number,
   none chosen installs nothing), with "stop saving passwords in Elvind" when
   one is chosen; "use containers", off (ADR 16; David, 2026-12-25); "use
   Elvind as default browser" (no summary: the choices
   were just made), then the tab turns into the new tab page.

The card stays for the whole first run: the step that ends slides away and
fades, the next slides in, the card takes the new height, and the long dot of
the step dots slides along with them. In the theme step the highlight slides to
the chosen theme and the backgrounds below cross over. A line of helium at the top grows with the steps.
Skipping keeps the defaults. At the end the card dissolves and the new tab page
comes in as usual. Sync is not a step (David, 2026-12-19): whoever wants it
turns it on in Settings. Settings > Appearance has "Rifai la configurazione
iniziale": the steps show again on the next new tab.

What each step changes (`elvind/welcome/welcome_steps.cc`): the browser color
scheme (Custom: dark with a night background, light with a day one) and the
new tab prefs; the default search engine; the shield level (Local State,
ADR 9); the import, with Chromium's importer and the browsers it finds (ADR 6);
the default browser, through the Windows settings; the password managers, from
the Chrome Web Store (an agreed exception to ADR 8, and only after "Start
browsing": no store icon is fetched before), each after Chromium's usual
confirmation, one after the other. Only once one is installed, and if the
switch is on, Elvind stops offering to save passwords
(`credentials_enable_service`); saved ones are still filled in.

## Consequences

- Patches `ntp-*` in `patches/elvind/` (search, prefs, handler, page,
  settings, texts in it, es, fr, de, pt-BR).
- The page needs a build on Windows and a check against the previews in the
  real browser before it is called done (David's method, ADR 10).

## First paint of a new profile (2026-12-25)

On a new profile nothing is in the shader cache yet, and each gradient took the
GPU's main thread 100-280 ms, with the whole window waiting. The shaders are
now compiled in the background (`graphite-precompile.patch`), and only until
the first run is over Aurora fades in 0.35 s after its plain color. Later
pages, and the look once it is in, are as before.

The shaders are a recorded list of the 50 pipelines used in light and dark at
100%, 125% and 150%, compiled in the order they are needed. When Skia changes
the log says "Outdated pipeline key" and the list has to be recorded again.
One wait of 70-85 ms is left, before the window shows its first image: two
shaders of the toolbar take 100 ms to compile and are needed after 45. They
cannot be shipped ready made, since the cache depends on the graphics card.

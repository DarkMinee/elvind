# 17. Settings, arranged again

Date: 2026-12-25. Status: accepted (David, 2026-12-25, preview
[docs/settings/preview.html](../settings/preview.html)).

## Context

Settings had 16 menu entries, some with a single row (default browser, reset),
and an Appearance page with more than 35 rows. David asked for settings that
are more intuitive, compact and tidy, with nothing lost.

## Decision

- Nine menu entries: Generale, Aspetto, Schede e barre, Privacy e scudo, Dati e
  dispositivi, Contenitori, Sistema; then Estensioni and Info su Elvind.
- Aspetto and Schede e barre have a small Elvind window on top. It changes
  while a value changes; a click on one of its parts goes to that setting.
- One row, one line. A line of explanation only where it changes the choice.
- Rare options are folded under "Altre opzioni", which unrolls with the timing
  of the ⋮ menu and says how many options inside differ from the default.
- A row that depends on another folds away when it does not apply. In a search
  it stays, faded, and says when it applies.
- Search looks in labels, choices, section names and the old page names.
- A value that is not the default shows "Torna al valore iniziale" on sliders,
  menus and segments, not on switches or personal choices (theme, background,
  layout, language, search engine).

The front pages are Elvind's own component; the detail pages (passwords,
certificates, sites, fonts, dictionaries...) stay Chromium's. Old addresses
(`/onStartup`, `/languages`, `/privacy`...) keep working and open the section
that now holds them. The list of where each row went is in
[docs/settings/map.md](../settings/map.md).

## Consequences

- The code is in `browser/settings/page`; `scripts/apply-patches.ps1` copies it
  to `chrome/browser/resources/settings/elvind_page`. The texts are in
  `browser/settings/strings.txt`, turned into patches by
  `scripts/make-settings-strings.py`.
- The older patches to the Appearance and Privacy pages stay for now: the
  detail pages still use files that they change. They can go in a cleanup.
- One combination is gone: tabs of the usual width with the icon only
  (accepted by David). "Icona" is always narrow. A profile that has it moves
  to "Icona".
- When Chromium adds a row to a page we replaced, it does not show up by
  itself: compare those pages at every Chromium update.

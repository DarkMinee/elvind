# 18. Pages prepared before the click

Date: 2026-12-30. Status: written, off, to be measured.

## Context

Elvind has to be much faster than Brave, and on pages seen before the two are
level: they share the engine. What is left is the time between the moment the
user aims at a link and the click.

Chromium prepares pages for the address bar and the bookmarks, and for links
only where the site asks for it with speculation rules. It can also add rules by
itself (`AutoSpeculationRules`), but leaves that off.

## Decision

`patches/elvind/prepared-pages.patch` gives that mechanism Elvind's own rules,
for every https page without rules of its own, once the page has loaded:

when the mouse stays on a link for 200 ms, the HTML of its page is fetched; no
script runs.

Prerendering when the mouse button goes down was tried and left out: in a first
look it was not faster (107 ms from release to first paint against 86 without,
12 loads each), and pressing without releasing already sent the request.

Limits, chosen for privacy and so that nothing happens without a click:

- only links to the same origin: no other site learns what was pointed at. The
  site itself can see that a page was fetched and not opened;
- no links that look like they act (sign out, delete, cart, download, vote...,
  in the languages of Elvind), or with `nofollow`, `download` or `onclick`;
- no addresses with a query (`?...`), where a request is more likely to do
  something;
- not with "Preload pages" off, on battery saver, or in a container.

Off until measured: `--enable-features=AutoSpeculationRules`.

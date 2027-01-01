# 20. Ad boxes are hidden before the page is drawn

Date: 2027-01-01. Status: proposed, not measured in a build yet.

## Context

The generic cosmetic rules name classes and ids, about 13,500 of them. The
shield looked which ones a page uses at `DOMContentLoaded` and at load (ADR 9).
Until then an empty ad box keeps its place: on Repubblica 284 px above the main
photo for about 250 ms, then the page jumps. The same on the Guardian.

Simulated at 60 Hz with a script of the developer tools:

- All the rules on every page from the start: boxes never drawn, but about
  5.5 ms and 4-5 MB for every document on a fast PC.
- Only the rules that the page needs: main photo of Repubblica 248 -> 188 ms
  (8 of 8 pairs), layout shift 0.110 -> 0.033, none left on the Guardian. Also
  at the first visit.
- Corriere loads 110 ms later if the box with the class `AdSense`, which a
  script adds for a moment, is hidden at once. It looks like a test for ad
  blockers.

Remembering per site what was hidden was thought of first. It does nothing for
first visits and is one more record of the sites visited.

## Decision

- The HTML parser shows every element to `ElvindEarlyHiding`. A class or id
  seen for the first time in the document is searched in a table of hashes; the
  rules of those found are added just before the styles are computed.
- Only elements from the HTML of the page. What scripts or `innerHTML` make is
  left to the two looks of before, which stay.
- Only rules with one class or id and nothing else. Longer ones stay with the
  two looks: some of them are slow on big pages.
- The table is made with the engine, kept next to it on disk as text, and
  shared by all renderers as read-only memory (256 KB in all).
- Exceptions, `generichide` and a shield turned off count as before.
- The second look adds only what the first did not.
- Off with `--disable-features=ElvindHideBoxesBeforePaint`.

## What stays different

- What a page writes with `document.write()` goes through the parser and is
  hidden early too, a bait written that way included.
- Boxes that no list knows still show, and so do those that a page or its
  scripts make later, until the next look.
- The rules are added as the user's own style: they also win over an
  `!important` of the page and reach into shadow trees.

# 18. Page-wide `:has()` rules: ask again before restyling

Date: 2026-12-31. Status: accepted, measured.

## Context

Some sites have rules that depend on the whole page, such as
`body:has(.dialog) .menu`. Chromium restyles every element those rules could
reach whenever something arrives that could matter to the `:has()`, without
checking whether its answer has changed. It has a TODO about this, and the code
was the same on its main branch on 2026-12-31.

Measured on pages seen before, with those rules made inert: load 521 ms sooner
on Corriere (of 1370), 151 on Gazzetta (of 649), 161 on Repubblica (of 446).
Nothing clear on Ansa, CNN and Wikipedia. The first paint does not change. That is the most
this decision can save.

## Decision

- `<html>` and `<body>` remember what each `:has()` answered when the styles
  that depend on it were computed.
- A change in the page only marks the element. Right before the styles are
  used, the conditions are asked again, once for all the changes; the elements
  are restyled only if an answer differs.
- When it is not certain that the answers tell everything (a `:has()` inside
  another, one rule that asks in two ways, more than 1024 conditions, `<body>`
  with an element after it and a rule for siblings), it works as in Chromium.
- Only `<html>` and `<body>`: elsewhere a `:has()` reaches few elements, and
  proving that nothing changed can cost more than the restyle.
- A condition that was not met can only be met by something new. If it looks at
  names, classes, ids and attributes, of an element and what it lies in, only
  the elements that are new or changed are looked at; up to 256, beyond that
  the whole page. Conditions with `+`, `~` or states such as `:checked` are
  always asked about the whole page. Not compiled yet. Off with
  `--disable-features=ElvindCheckOnlyNewForHas`.
- Off with `--disable-features=ElvindCheckHasAnswers`.

## First try

It gave up whenever the page had any rule like `.q:has(.r) + .s`, as the sets of
all the `:has()` of a page come together. Corriere, Gazzetta, Repubblica and
Ansa all have one, so it never acted there. Now only an element that really
follows `<body>` counts.

## Result

Pages seen before, same build with the feature on and off, 10 pairs, order
rotated. Median change, in ms, with its interval.

| Site | Load, off | Change |
|---|---|---|
| Corriere | 1633 | -465 [-482, -380] |
| Gazzetta | 823 | -173 [-238, -92] |
| Repubblica | 462 | -89 [-122, -9] |
| Ansa | 1299 | +47 [-50, +135], no rule of this kind on `<html>` or `<body>` |

Guardian, BBC, CNN and Wikipedia: nothing clear, but only 5 pairs, too few to
exclude a small loss. The first paint does not change. Pages never seen before
were not measured.

- 1350 of 1350 of the Blink tests run (build without DCHECKs); the 101 `:has()`
  web test pages give the same results on and off.
- Styles compared with those of a full restyle on 8 sites, while loading, after
  it, scrolling and opening menus: no difference.
- On Corriere the answer had changed 3 times out of 108.

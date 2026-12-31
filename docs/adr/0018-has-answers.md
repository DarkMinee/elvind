# 18. Page-wide `:has()` rules: ask again before restyling

Date: 2026-12-31. Status: compiled, passes Blink's tests;
to be measured again.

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
- Off with `--disable-features=ElvindCheckHasAnswers`.

## First try

It gave up whenever the page had any rule like `.q:has(.r) + .s`, as the sets of
all the `:has()` of a page come together. Corriere, Gazzetta, Repubblica and
Ansa all have one, so it never acted there. Now only an element that really
follows `<body>` counts.

## To check

Blink's own `:has()` tests with the feature on, the pages looking the same on
and off, and the time really saved.

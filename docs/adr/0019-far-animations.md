# 19. Endless background animations rest while far from the screen

Date: 2026-12-31. Status: accepted, measured.

## Context

News pages fill the place of pictures that are still to come with grey boxes,
and a light runs over them: an endless CSS animation of `background-position`.
Chromium computes it on the main thread, for every box and in every frame,
wherever the box is. While Corriere loads about 67 of them run more than a
screen away, on Ansa about 92.

Measured with a script that pauses them there, against the same script that
does not, pages seen before, 8 pairs: load 83 ms sooner on Corriere [62, 112],
113 on Ansa [66, 252]. The first paint does not change. Gazzetta, Repubblica,
CNN, BBC and YouTube (signed out) have none. The screen ran at 239 Hz; at 60 Hz
the gain should be smaller. That is about the most this decision can save.

## Decision

- An animation rests when its element is more than one and a half screens away.
  An `IntersectionObserver` of the browser says so, as for
  `content-visibility: auto`.
- Only endless animations with nothing but `background-position`. They cannot
  move anything, change the layout or have a last value.
- Only the values stop. Time, events, promises and `getAnimations()` go on.
- When script reads the position of a background, in any element, all of them
  get the values of now first. So does `commitStyles()`.
- Not inside something with a transform animation, which the compositor may
  bring to the screen without telling the page. Not in frames inside the page.
- Off with `--disable-features=ElvindRestFarAnimations`.

## Result

Load of pages seen before, on against off, 10 pairs: Corriere 69 ms sooner
[24, 91], in 9 of 10. Ansa 47 ms sooner [-7, 91], in 8 of 10, so not certain;
its boxes arrive in batches and need some frames before they are known to be
far. Gazzetta (5 pairs) and the first paint do not change. With the page at
rest, one run each, a second of Ansa takes 48 ms of style work instead of 268,
a second of Corriere 31 instead of 55.

446 pages of web tests give the same results on and off (reference images were
not compared).

## What stays different

- A very fast scroll that covers one and a half screens within a frame can show
  one frame with an older position of the light.
- A printed page can show the light of a far box where it was when it rested.
- Frames are still produced at the same rate.

# 10. Motion: the chosen animations

Date: 2026-12-11. Status: accepted (choices approved by David, 2026-12-09 to
2026-12-11); not built yet.

## Context

Motion is the point of Elvind (README, "Goals"). An earlier draft of this
ADR (branch `feat/motion`, 2026-12-09) proposed plain tokens and four simple
choreographies. David found them "too normal" and asked for animations that
are unusual, but clean: no wobble, no bounce, no curved paths. Every part of
the browser was then prototyped and chosen one by one on a preview page.

**Reference.** The preview page is
https://claude.ai/artifact/2X784G7wZLM4WR2cs9aEqR (section "Approvate").
Where a preview and this file disagree, **this file wins**: some older
previews show intermediate steps.

Chromium can animate in two ways: bounds animations on the UI thread
(`gfx::SlideAnimation`, `views::BoundsAnimator`, the tab strip's
`TabAnimation`) and layer animations on the compositor
(`views::AnimationBuilder`, `ui::LayerAnimator`, transform and opacity only).
Effects that are neither (blur, particles, the drop shape) are drawn with
Skia on a layer of their own.

## Decision

### 1. General rules

- **Clean.** No bounce, no overshoot, no wobble; paths are straight
  (they may straighten at the end, never curve back).
- **Compositor first.** Transform and opacity on layers. Bounds animations
  only where Chromium's layout needs them (tab widths, page width when the
  side panel opens).
- **Interruptible.** A new action starts from where the current animation
  is, never from the start, and never jumps.
- **Exits are faster than entrances.**
- **Reduce motion.** With the Windows setting "Show animations" off, or
  *Settings > Appearance > Animations* set to *Reduced*, movement becomes a
  short fade or a plain slide; *Off* removes animations.
- **Feature flags.** Everything is behind `ElvindMotion` (on by default) and
  one flag per part (`ElvindMotionTabs`, `ElvindMotionOmnibox`, …), so any
  part can be turned off with `--disable-features=` and compared with
  Chromium.
- **Budget.** No dropped frames at 60 Hz on the reference PC, ≤ 1% at
  120 Hz, checked by a throughput test per choreography
  (`ui::AnimationThroughputReporter`).
- **Colours.** The helium gradient is `#8B5CF6 → #FFA985` (violet to peach);
  "helium line" below means a thin line with this gradient.

### 2. Shared timings

| Token | Value | Used by |
|---|---|---|
| `kFocusBlur` | 0.36 s, blurred and larger → sharp | open tab, duplicate, new-tab search ("A fuoco") |
| `kFocusSlot` | 0.26 s | the tab strip opens room for a tab |
| `kUnroll` | 0.30 s open, rows every 35 ms, highlight 0.20 s, close 0.22 s | address bar suggestions, ⋮ menu, submenus, side panel, permission panels |
| `kToggle` | 0.30 s | switches and check boxes |
| `kSpringScroll` | critically damped spring, speed limit on long jumps (~1/3 s when close) | Ctrl+F, scrolling to a target |

The same token means the same code: "A fuoco" in the duplicate is the very
animation used to open a tab.

### 3. Tabs

- **Switch tab: Liquido.** The active-tab highlight flows like a drop to the
  new tab.
- **Open tab: A fuoco.** The tab appears as a blurred cloud that comes into
  focus (`kFocusBlur`) while its slot opens (`kFocusSlot`). The page grows
  as a circle from under the tab. A tab opened in the background shows a
  small circle inside the tab instead.
- **Close tab: dust.** The page shrinks back into the tab as a circle; the
  tab breaks into fine dust (about 600 grains of 1–2 px, in the tab's own
  colours) carried away by the wind to the right, under a second.
- **Duplicate.** A piece detaches from the side of the original tab like a
  drop, slides, grows smoothly into a cloud, then comes into focus exactly as
  "Open tab".
- **Move tab: Trascina.** The tab follows the pointer, the others make room;
  no wobble.
- **Detach tab: Goccia.** Holding the tab and pulling down, it stretches
  like a drop from the point that was clicked; the part left in the strip
  fades and narrows as it stretches. Released before it breaks off, it goes
  back to its place. Break-off distance in *Settings > Appearance > Tabs*:
  Short ~40 px (default), Medium ~60 px, Long ~100 px.
- **Hover card.** A drop shape that follows the pointer along the tab.
- **Tab groups: Pulita col numero (D2).** Clean collapse and expand like
  Brave, with the tab count in the group label; while collapsing, the label
  grows by 3.5% per tab it swallows (max 6 tabs), then returns to normal.
- **Loading icon: Elio che si chiude, Respiro.** A thin arc with the helium
  gradient, about 40% slower than Chromium's, with a breathing rhythm; at the
  end it closes into a circle that widens and fades while the site icon comes
  into focus.

### 4. New tab page and windows

- Background: *Aurora boreale* (default) or *Seta*, night and day versions
  following the theme (Automatic / Light / Dark / Custom, chosen at first
  run).
- The search box enters with *Condensa* (blurred and larger → sharp,
  ~1.1 s); the word "elvind" appears letter by letter.
- Incognito window: *Nebbia* (fog).

### 5. Address bar, navigation and find

- **Focus.** A new tab puts the caret in the address bar but does not widen
  it; it widens only on a user gesture (click, Ctrl+L, first letter).
  Returning to a tab never reopens it by itself.
- **Barra curata + frecce + linea.** Smooth widening with a violet outline;
  the suggestions unroll (`kUnroll`); the highlight slides between rows with
  the arrow keys; Enter closes the list, the bar narrows, and the helium line
  runs below the bar while the page loads. No text flying into the bar.
- **Back / forward:** Chromium's own, plus the helium loading line, which is
  shown for every page load.
- **Ctrl+F:** Chromium's find bar. Previous/next scroll to the match with
  `kSpringScroll`, never a jump; quick clicks retarget on the fly and
  reverse by slowing down first.
- **End of scroll: Elastico,** like Safari on the Mac (Chromium's elastic
  overscroll, enabled on Windows; no reload on Windows). Android, later:
  pull down past a threshold at the top to reload.

### 6. Menus, panels and controls

- **⋮ menu: Si srotola** (`kUnroll`), submenus the same.
- **Side panel: Si srotola.** The page narrows to make room; the content
  unrolls row by row; switching section rolls the old content up and unrolls
  the new. Content: Chromium's (bookmarks, reading list, history, reading
  mode, extensions). With vertical tabs: tabs on the left, panel on the
  right.
- **Switches and check boxes: goccia rifinita + tastiera** (`kToggle`).
  The knob presses in slightly when clicked; while moving, its front edge
  leads and the back follows, so it is almost twice as long halfway, then
  round again on arrival, no bounce. The helium gradient fills the track
  following the knob's back edge. The knob can be dragged; released past
  half, it goes to the other side. Check boxes fill with a drop from the
  centre, then the tick is drawn. With the keyboard, a violet focus outline
  slides from control to control on Tab; Space toggles with the same motion.
  No reflection on the knob. Applies to Settings, Extensions, site settings
  and the shield panel.
- **Context menu and toasts:** Chromium's own.

### 7. Shield, bookmarks and downloads

- **Shield: Lampo d'elio.**
- **Bookmark: Stella cometa.** A star flies in a straight line, with a helium
  trail, to the exact place where the bookmark is saved, and arrives calmly
  (fade and glow, ~0.2 s), no bounce.
- **Download: Cometa, numero nell'icona.** A small comet starts from the
  point that was clicked (from the address bar when there was no click) and
  flies almost straight to the download button, straightening at the end. The
  button gets a progress ring open at the bottom, at a medium distance from
  the icon, filled with the average progress of the downloads; adding a file
  adjusts it smoothly, never jumping back. A faint glow runs along the filled
  part, from start to end. The number of downloads in progress sits inside
  the ring instead of the arrow; a tick replaces it when all are done. No
  popup when a download starts; the "finished" popup shortens long names with
  "…" but always shows the whole extension.

### 8. Permission requests: Etichetta nella barra

- **Request.** A violet label comes out of the padlock and the panel unrolls
  from it (`kUnroll`); after the answer everything shrinks into an icon in a
  *capsule* next to the padlock. Requests come one at a time in the same
  panel ("1 of 2"). Camera and microphone asked together are one request with
  one Allow / Block, then two separate icons.
- **Extra options** sit in the panel before the buttons: camera and
  microphone device (plus pan/zoom), USB / Bluetooth / serial device list
  (scanning shown with the helium arc), screen share tab / window / screen
  plus audio, files read first and write asked separately later. Drop-down
  lists use the menu colour and drop from their field as one piece.
- **Capsule.** Absent if the site never asked for a permission; present once
  it asked for at least one, even if denied, also in earlier visits. The
  domain in the address bar is always visible; the path fades out.
- **Order in the capsule:** 0 request in progress; 1 in use (subtle 4 px
  peach dot, always visible even beyond two); 2 denied permissions the site
  tries to use on this page ("Camera blocked" note for 2–3 s once, not when
  you denied it during this visit; stays in view while you stay on the
  page); 3 granted, not in use; 4 other denied. Inside each group: camera,
  microphone, location, notifications, clipboard, devices, pop-ups,
  automatic downloads, sound, sensors, others. Screen sharing appears only
  while in use.
- **At most two icons** in view, the rest in "+N". Group changes happen
  immediately; when use ends, the icon waits ~1 s, then slides back to its
  place.
- **Colours.** Capsule: crossed out = blocked, grey = ask every time. List:
  green = allowed, peach = for a limited time / ask, grey = blocked.
- **Clicking an icon or "+N"** opens the list of the site's permissions;
  each row unrolls in place with all its options (location: allow / only
  this time / ask every time / block; notifications without "only this
  time"; camera and microphone with the device), and a link to the site
  settings at the bottom.

### 9. Code

- `browser/motion/`: the tokens above, the spring turned into a
  `gfx::LinearTimingFunction`, helpers that start a `views::AnimationBuilder`
  from a token, the reduce-motion setting.
- Skia effects (dust, drop, blur-to-focus, comet) in
  `browser/motion/effects/`, each on its own layer, each with a fallback
  fade for *Reduced*.
- Small patches at the points where Chromium starts each animation (tab
  strip, omnibox popup, bubbles, side panel, download button, permission
  chip). Internal pages (Settings, Extensions) use CSS from a shared
  `elvind-motion.css`.

### 10. Order of work

Simplest first, one pull request per part, each behind its flag:
switches and check boxes, ⋮ menu and side panel (`kUnroll`), address bar and
loading line, loading icon, tab open / close / duplicate, the other tab
animations, downloads and bookmarks, permission requests.

## Consequences

- Timings live in one place; the same choreography is the same code.
- Some effects (dust, drop, comet) need Skia drawing of our own; they must
  meet the frame budget or fall back to a simpler version.
- Each part can be turned off and compared with Chromium, which also keeps
  rebasing to new Chromium versions manageable.
- The numbers are a starting point; they will be tuned on screen with David
  in the real browser.

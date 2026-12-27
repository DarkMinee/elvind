# 10. Motion: tokens, rules and the choreography of every component

Date: 2026-12-11, updated 2026-12-17. Status: accepted (David, 2026-12-09
to 2026-12-11); built on branch `feat/motion-switches` and tested by David
from 2026-12-12 to 2026-12-16.

Built: the tokens and everything in sections 3 and 4, with the changes
David asked for after trying them in the browser (marked *after testing*).
Not yet: in find in page, the spring and the result a third down the page
(for now Blink's smooth scroll, which centres it). David will try the elastic end of scrolling on a laptop touchpad once
there is a release to download.

## Context

Motion is the point of Elvind (README, "Goals"): animations must feel
fluid and light, never slow browsing down, and respect the system "reduce
motion" setting. Chromium's own interface animates in two ways:

- **Bounds animations on the UI thread** (`gfx::SlideAnimation`,
  `views::BoundsAnimator`, the tab strip's `TabAnimation`): every frame
  lays out and repaints views. Simple, but a busy UI thread drops frames.
- **Layer animations on the compositor** (`views::AnimationBuilder`,
  `ui::LayerAnimator`): transform and opacity of a layer, run by cc; they
  keep running smoothly while the UI thread works.

Curves available: `gfx::Tween` presets, `gfx::CubicBezierTimingFunction`,
and `gfx::LinearTimingFunction`, a piecewise-linear curve (like CSS
`linear()`) that can follow a sampled spring. Chromium already reads the
Windows animation setting (`gfx::Animation::PrefersReducedMotion`), and
`ui::AnimationThroughputReporter` measures the smoothness of layer
animations.

David chose every animation below from interactive previews, between
2026-12-09 and 2026-12-11. The previews are kept in the repository as
`docs/motion/preview.html` (open it in any browser; "Rallentatore ×4"
slows everything down). Each choreography below names its preview id. The
page lists the approved ones first; the rest are rejected ideas, kept only
for comparison.

## Decision

### 1. Tokens

All animations in Elvind take their timing from one place,
`browser/motion/motion_tokens.h`. No duration or curve is written anywhere
else.

Durations:

| Token | ms | Used for |
|---|---|---|
| `kInstant` | 0 | reduced motion |
| `kQuick` | 90 | press, small exits |
| `kStagger` | 35 | delay between rows that unroll one after another |
| `kShort` | 200 | highlight gliding between rows, small state changes, closing a list |
| `kMedium` | 300 | lists and menus unrolling, side panel content |
| `kLong` | 380 | address bar widening, panels, switches |
| `kExtraLong` | 560 | flights (bookmark star) |

Curves:

| Token | Curve | Used for |
|---|---|---|
| `kSoft` | cubic-bezier(0.2, 0.8, 0.2, 1) | Elvind's default: moving, widening, unrolling |
| `kStandard` | cubic-bezier(0.2, 0, 0, 1) | small moves between two places |
| `kExit` | cubic-bezier(0.4, 0, 1, 1) | things that leave or fold up |
| `kDrop` | cubic-bezier(0.3, 0.7, 0.3, 1) | drop shapes (switches) |
| `kFade` | linear | opacity only |

Springs are used only where something follows the user (scrolling to a
find result, a dragged tab). They are critically damped: **no overshoot,
no bounce, no wobble anywhere in Elvind** (David asked for this several
times). A spring is turned into a `gfx::LinearTimingFunction` with 30
samples when it does not need to be retargeted.

| Token | Stiffness | Damping | Damping ratio | Used for |
|---|---|---|---|---|
| `kCalm` | 600 | 49 | 1.0 | default spring |
| `kFollow` | ω = 12 rad/s | critical | 1.0 | scroll to a find result, retargeted on every press |

Colours of motion: the Elio gradient, violet `#8B5CF6` → peach `#FFA985`,
as in the logo and the shield.

### 2. Rules

- **Compositor first.** Animate transform, opacity, clip and blur on
  layers. Bounds animations only where Chromium's layout needs them (tab
  width, side panel width, address bar width).
- **Interruptible.** A new action starts from where the current animation
  is, never from the start: a tab closed while opening, a menu closed while
  opening, a switch clicked three times quickly, the find bar's arrows
  pressed repeatedly.
- **No bounce.** Things arrive and stop. Overshoot, wobble and tilt were
  rejected for every component.
- **Exits are faster than entrances**, so the interface never waits.
- **One family per gesture.** Lists unroll (address bar, menus, permission
  boxes, side panel), new things come into focus (tabs), small objects
  fly in a straight line with a short trail (bookmark star, download
  comet), soft controls behave like drops (switches, tearing a tab, tab
  preview).
- **Reduce motion.** With the Windows setting "Show animations" off, or the
  Elvind setting set to *Reduced*, movement becomes instant. Fades of up to
  100 ms remain, so changes are still visible. *Off* removes the fades too.
- **Budget.** At 60 Hz, a choreography may not drop frames on the reference
  PC. At 120 Hz, at most 1% of frames may be dropped. Every choreography
  has an automated test that runs it with `ui::AnimationThroughputReporter`
  and fails above its budget.

### 3. Choreographies

#### Tabs

- **Open a tab: "A fuoco"** (`nt-fuoco`). The slot opens (260 ms) and the
  new tab appears as a blurred cloud that comes into focus: blur 10 px → 0,
  scale 0.94 → 1, opacity 0 → 1, 360 ms, 40 ms delay. *After testing*
  (David, 2026-12-11): no circle revealing the new page, which had to wait
  for the page to load; only the tab comes into focus.
- **Close a tab** (`nt-fuoco`). The page shrinks back as a circle into the
  tab; the tab dissolves into fine dust (its own colours) eroded left to
  right and blown to the right; the gap closes.
- **Duplicate a tab: "si stacca un pezzo"** (`dup-goccia`). A piece swells
  out of the right side of the tab (~170 ms), slides into the opening slot
  while its neck snaps, grows (~440 ms, ease-out) and blurs into the cloud
  from which the copy comes into focus. The copy uses the same code as
  "Open a tab", not a copy of it.
- **Active tab** ("Liquido", first previews): the active tab's background
  is a drop that stretches toward the new tab and settles there. *Built*
  (2026-12-24, `browser/tabs/liquid.h`), in the strip and in the column. Two
  shapes: the one that leads covers both tabs at 45% of its way and arrives in
  520 ms, `cubic-bezier(.5, 0, .1, 1)`; the one that follows waits 30% of the
  time and arrives in 760 ms with the soft curve, without overshoot. The thread
  between them thins and breaks when they are 26 px apart. The outline of the
  two is one path, computed, not a blur and a threshold as in the preview: no
  filter to run and, at the end, exactly the fill of the tab. Another change
  goes on from the shape the drop has. Page, titles and icons change at once.
  The plain change stays when a tab is out of sight, for split tabs, with an
  image as theme, and when tabs open, close or are dragged. Switch:
  `ElvindLiquidTab`.
- **Move a tab: "Trascina"** (`trascina`). The tab lifts with a shadow and
  follows the pointer; the others make room. No tilt, no bounce. David may
  revisit it once it runs in the browser.
- **Tear a tab into a window: "Goccia"** (`st-goccia`). Dragging down, the
  tab stretches into a drop hanging from the exact point where it was
  grabbed, by a neck that thins with distance; the part left in the strip
  shrinks toward that point (to ~1/3 width, 1/2 height). Past the threshold
  the neck snaps, the rest is drawn back, and the drop opens into the new
  window, which follows the pointer. Released before the snap, the drop
  goes back smoothly. The threshold is a setting: Short 40 px (default),
  Medium 60, Long 100, from the edge of the strip or of the column
  (*built* 2026-12-24: Settings > Appearance, `elvind.tabs.detach_distance`);
  it is Chromium's tab-drag detach threshold. Another window still takes a tab
  only from 15 px. The drop
  needs a blur + alpha-threshold pass in Skia (metaballs).
- **Tab preview on hover: "Goccia che segue il mouse"** (`pv-goccia2`). A
  drop falls from the tab and widens into the preview card; the neck
  disappears. The card then follows the pointer horizontally, smoothed and
  kept inside the window. *After testing* (David, 2026-12-12): a short
  fade instead of the drop, which felt slow when moving from tab to tab.
- **Tab groups: "Pulita col numero che cresce"** (`grp-clean-d2`).
  Collapsing, the tabs fold one by one, from the last, into the group chip;
  each one adds 1 to the count on the chip, which grows 3.5% per tab (at
  most 6 tabs) and eases back to its size at the end. Expanding, the tabs
  widen and the count fades. Only the chip's background grows: its name
  and count stay sharp. Expanding, the tabs come out one at a time at
  their final width and the other tabs keep theirs.
- **Loading icon in the tab: "Elio che si chiude: respiro"**
  (`spin-respiro`). Waiting: a faint violet arc turns slowly
  counter-clockwise (1.5 s a turn). Loading: a thin arc (1.4 px instead of
  2) in the Elio gradient turns once every 1.55 s while it "breathes"
  (length 5 ↔ 28 of 38, 1.85 s). Done: the arc stops where it is, closes
  into a ring (300 ms), the ring widens ×1.6 and fades (380 ms) while the
  site icon comes into focus in the middle (blur 4 px → 0, scale 0.7 → 1,
  360 ms).

**Vertical tabs** (David, 2026-12-24): the same choreographies, code and
timings, with the axis turned.

- Open, and the slots that open, close and move: as above (260 ms, soft
  curve). A tab opened in the background comes into focus too.
- Close: the dust is blown towards the page and passes over it; from a
  column on the right it is eroded from right to left. The tab is gone in
  250 ms instead of 450: the one below comes up under all of it at once.
- Duplicate: the piece comes off the bottom of the tab.
- Move: lift and shadow for tabs, groups, split and pinned tabs.
- Tear: the drop is pulled towards the page, right or left. The threshold is
  counted from the edge of the column. In a wide column the first 20 px
  sideways do nothing, since the pointer wanders while it moves a tab.
- Groups: the tabs fold one by one from the last, and the chip grows 3.5%
  for each; it is square in a column of icons, so it grows on every side.
- Pin and unpin: the tab flies between the two areas, as in the strip.
- Active tab: the drop runs down the column behind icons, chips and group lines.
- In a column of icons what moves is the square of 28 px, not all the row.
  It keeps its icon while it is dragged, and can be dragged from the X too,
  that under the pointer takes most of it.

**Tabs move to the side: "Si ripiega e si srotola"** (David, 2026-12-25;
preview `docs/motion/tab-layout-switch.html`, proposal 2;
`browser/tabs/layout_switch.h`). When the tabs go from the row to the column:

- 0-190 ms: the tabs of the row slide straight into the first one and vanish,
  the first one last;
- from 130 ms: the column opens while the page narrows (300 ms, soft curve);
- from 190 ms: the items of the column unroll from the top, one every 35 ms
  (at most 260 ms in all), 300 ms each, 16 px down plus a fade.

From the column to the row it is the reverse: the column folds upwards and
closes from 60 ms, then the row unrolls from the left (22 px). Group chips and
the new tab button move as the tabs do; the group lines fade out at the start
and come back at the end. No bounce, and row and column are never both full.

What moves are pictures of the items that can be seen, each in its own layer:
the window takes its new layout at once and only opens or closes the column a
bit at a time. The page takes its new size with the column, step by step: with the
whole change at the end (as until 2026-12-26) what is centred in it jumped. The two buttons on
top of the column are not pictures: they come and go with it. Switching again on
the way plays the same pictures backwards. A tab that opens, closes or becomes
the active one, or a window that changes size, ends it at once. Switch:
`ElvindTabLayoutSwitch`.

#### Address bar and navigation

- **Address bar: "Barra curata + frecce + linea"** (`barra-cd`). The bar
  widens on click, Ctrl+L or the first typed letter, not when a new tab
  only takes focus (already on this branch,
  `address-bar-widen-on-click.patch`): 380 ms `kSoft`, a little lighter,
  thin violet outline. The suggestions unroll from the top (clip, 300 ms),
  rows `kStagger` apart. With the arrow keys the highlight glides between
  rows (200 ms) and the bar shows the chosen text. Enter: the list folds up
  into the bar, the bar shrinks back and loses its outline.
- **Loading line** (`nav-linea`). On every page load (link, Enter, reload,
  back, forward) a thin Elio-gradient line runs under the narrow address
  bar, following the real load progress.
- **Back and forward.** Chromium's (touchpad arrow at the edge, buttons
  switch at once), plus the loading line.
- **Find in page: "scorrimento fluido"** (`trova-fluido`). Chromium's find
  bar. Next and previous (arrows or Enter) scroll smoothly so the result
  lands about a third down the page, never a jump. The scroll is the
  `kFollow` spring, at most 4200 px/s; each press only changes its target,
  keeping position and speed, so reversing direction slows down and goes
  back. Going from the last result to the first also scrolls.
- **End of scrolling: "Elastico (come Safari)"** (`fine-safari`). The page
  moves a little past the edge with resistance and springs back without
  oscillating, at the top and at the bottom: Chromium's elastic overscroll
  (Mac), turned on and tuned on Windows. On Android (later): pull to
  refresh at the top, as the system does.

#### Menus, panels and controls

- **Main menu ⋮: "si srotola"** (`menu-srotola`). Same timings as the
  suggestions: unrolls from the top (300 ms, from opacity 0.6), items
  `kStagger` apart (each 220 ms, 6 px down → in place); the highlight
  glides between items (200 ms); submenus unroll the same way; closing
  folds up (220 ms `kExit`, to opacity 0.4). *After testing*
  (2026-12-12): one highlight per menu glides from where it is to the chosen
  item, 110 ms under the mouse and 200 ms with the arrow keys.
- **Side panel: "si srotola"** (`side-srotola`). The panel opens on the
  right while the page narrows (340 ms `kSoft`); its content unrolls like
  the menu. Switching section, the old content folds up (200 ms), the new
  one unrolls, and an Elio-gradient underline glides under the chosen
  section. Content for now: Chromium's (bookmarks, history, reading list,
  reading mode, extensions). With vertical tabs on the left, the panel
  stays on the right.
- **Switches and check boxes: "goccia rifinita + tastiera"**
  (`sw-goccia3`), in Settings, the extensions page, site settings and the
  shield panel. The knob is a drop: pressed, it flattens a little; then its
  front edge leaves first and its back edge follows, so halfway it is
  1.6–2× longer and a little flatter; it is round again on arrival, without
  bouncing (400 ms `kDrop`). The Elio gradient fills the track behind the
  drop's back edge. It can be dragged: the drop stretches toward the
  pointer and, on release, goes to the nearer side. A check box fills like
  a drop that falls and spreads, then the tick draws itself. With the
  keyboard, the violet focus ring (2 px) glides from control to control
  (Tab) and Space toggles with the same motion. No reflection on the knob.
- **Permission requests: "Etichetta nella barra"** (`perm-completa` is the
  reference; `perm-o-*` and `perm-d-*` show single cases). See section 4.

#### Other surfaces

- **Bookmark: "Stella cometa"** (`pref-scia`). The star squashes and fills
  with the Elio gradient, the bookmark box opens, the exact slot where the
  bookmark is saved opens in the bookmarks bar, and the star flies there in
  a straight line (560 ms, ease-out) with a short gradient trail that
  shortens as it slows down. It lands calmly: fade, scale 0.92 → 1 in
  220 ms, a faint glow at the edge that fades.
  The bookmarks bar has a setting (*Settings > Appearance*, David
  2026-12-11): **always visible** (default), **shown on hover** (hidden, it slides
  open when the pointer reaches the bottom edge of the toolbar), or
  **removed**. When it is hidden, a new bookmark slides the bar open
  smoothly, plays the comet, then closes it. When it is removed there is no
  flight: only the star in the address bar fills.
- **Download: "Cometa, numero nell'icona"** (`dl-cometa-int`). A small
  comet leaves from the point that was clicked, even if the pointer or the
  page has moved since (with no click, from the address bar: confirmed by
  David, 2026-12-17) and flies to the download icon, wherever it is in the
  toolbar, on a nearly straight path with a slight curve that changes every
  time; the mouse pointer pushes it aside a little. Near the icon (~120 px)
  it straightens and goes in, without circling. The icon shows a ring
  (radius ~15 px, open ~70° at the bottom, Elio gradient) filled by the
  average progress of the active downloads, never going back when a file
  is added, with a faint sheen that runs from the start of the ring to the
  fill point, pauses and runs again; inside the ring, the number of
  downloads in progress; when all are done the number becomes a tick and
  fades. A finished file grows out of the icon as a card (type, name with
  its full extension, size, "Apri"), counts further files in place ("N
  file scaricati") and shrinks back into the icon.
- **Incognito window: "Nebbia"** (`incognito`). A dark violet mist rises
  from the bottom and fills the new window; as it clears, the incognito
  symbol and text emerge. *After testing* (David, 2026-12-13): only on
  opening; closing the window has no mist.
- **Shield** ("Lampo d'elio", first previews). When it blocks, a ring of
  light leaves the shield, once per page. The counter stays off by default
  (ADR 9). Without the wobble of the first preview, as for everything else.
  The panel that opens from the shield will get a new look (David,
  2026-12-17); previews first.
- **New tab page.** Backgrounds: "Aurora" by default and "Seta", following
  the Windows light or dark theme (separate decision).

#### Kept as in Chromium, for now

The right-click menu and short messages (toasts). David may revisit them.

### 4. Permission requests

The capsule:

- A violet capsule next to the padlock holds the permission icons. It is
  there when the site has asked for at least one permission, granted or
  denied, now or in a past visit; otherwise there is only the padlock. It
  never loses its background.
- It widens to the right with a label ("Posizione", "Notifiche · 2 di 2",
  "4 permessi", "Fotocamera bloccata") and shrinks back to its icons.
- Denied: grey, crossed-out icon.
- In use: a small faint dot (4 px, soft pink-peach) that fades slowly
  (2.4 s).
- Hover: the name ("Microfono · in uso").

Order of the icons. Two places are visible, the rest go into "+N":

1. the request being answered (its box is open);
2. permissions in use, always visible, even beyond two;
3. denied permissions the site is trying to use (the browser refuses the
   call, so it knows), until the page changes or reloads; the capsule
   says "… bloccata" once, not on every retry, and not if the user denied
   it moments ago;
4. granted permissions by importance: camera, microphone, location,
   notifications, clipboard, devices (USB, Bluetooth, serial, MIDI), pop-ups
   and redirects, automatic downloads, sounds, sensors, others;
5. denied permissions the site is not trying to use.

Screen sharing appears only while in use. Changes apply at once and the
icons slide to their new place; when a permission stops being used, they
slide back after about a second, so a site that switches the microphone on
and off does not make them jump.

The box:

- It unrolls from the capsule with the menu's timings.
- Several requests in a row keep the box open and change its content in
  place ("1 di 2" → "2 di 2").
- Camera and microphone asked together share one box and one answer (the
  web API is all or nothing); afterwards they are two separate icons.
- In the list of the site's permissions each one opens in place with its
  real options: Consenti / Solo questa volta / Chiedi ogni volta / Blocca;
  notifications have no "Solo questa volta".
- Requests with more options, all in the same style:
  - camera and microphone: device choice, and camera movement and zoom;
  - screen sharing: tab, window or whole screen, plus audio;
  - USB, Bluetooth and serial devices: the list fills as devices are
    found, each row sliding in;
  - files and folders: read first, writing asked separately.
- Opened drop-down lists have the menu colour and are joined to their
  field.
- Partial grants show their detail in the list ("USB · Stampante 3D"),
  with "Rimuovi accesso".
- Long addresses: the site name is never cut; the rest of the address ends
  with "…".

### 5. Code

- `browser/motion/`:
  - the tokens;
  - `Spring` (critically damped, retargetable);
  - helpers that start a `views::AnimationBuilder` from a token;
  - the reduce-motion setting.
- **Settings > Appearance:** "Animations: full / reduced / off", and the
  tab detach distance (Short / Medium / Long).
- **Feature `ElvindMotion`:** on by default. With
  `--disable-features=ElvindMotion`, Chromium's own animations come back,
  for comparison.
- **Patches:** small, at the points where Chromium starts each animation
  (tab strip, omnibox popup, bubbles and menus, side panel, download
  button, throbber, find bar).
- **Effects that need more than transform and opacity:**
  - blur: `ui::Layer` filters;
  - the drop shapes (tearing a tab, tab preview, duplicate): a Skia blur +
    alpha-threshold pass;
  - dust: a short-lived particle layer;
  - comet and star trails: a painted layer.
- **WebUI pages** (Settings, extensions, site settings): the switches are
  CSS and Web Animations in Chromium's `cr-toggle` and `cr-checkbox`.

Order of work, simplest first:

1. tokens and reduce motion;
2. switches and check boxes;
3. menus and the side panel;
4. address bar and loading line;
5. tab open, close and duplicate;
6. throbber;
7. find in page and overscroll;
8. bookmark star and download comet;
9. permission capsule;
10. dragging, tearing, preview and groups;
11. incognito.

## Consequences

- Every new animation uses tokens from this file. Changing how all of
  Elvind feels takes one edit.
- The tab strip keeps Chromium's layout. Elvind changes its timing and adds
  layer effects; it does not rewrite the strip.
- Each choreography needs a throughput test, so the interactive UI tests
  have to build and run on the build machine.
- The drop and dust effects cost GPU time. They must stay within the frame
  budget on the reference PC, or be simplified.
- The permission capsule changes how Chromium shows permission indicators
  and chips in the address bar: a larger patch than the others, to be kept
  up to date with each Chromium release.
- When a rule here changes, the previews of the same component in
  `docs/motion/preview.html` must be checked again, so that none of them
  shows the old rule.

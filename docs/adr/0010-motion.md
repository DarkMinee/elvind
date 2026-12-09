# 10. Motion system: tokens and the first choreographies

Date: 2026-12-09. Status: proposed, waiting for David's approval.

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

## Decision (proposed)

### 1. Tokens

All animations in Elvind take their timing from one place,
`browser/motion/motion_tokens.h`. No duration or curve is written anywhere
else.

Durations:

| Token | ms | Used for |
|---|---|---|
| `kInstant` | 0 | reduced motion |
| `kQuick` | 90 | hover, press, small exits |
| `kShort` | 150 | menus, popups, small state changes |
| `kMedium` | 220 | tabs, address bar |
| `kLong` | 320 | side panels, larger surfaces |
| `kExtraLong` | 450 | page transitions |

Curves:

| Token | Curve | Used for |
|---|---|---|
| `kStandard` | cubic-bezier(0.2, 0, 0, 1) | moving between two places |
| `kEnter` | cubic-bezier(0, 0, 0, 1) | things that appear (decelerate) |
| `kExit` | cubic-bezier(0.3, 0, 1, 1) | things that leave (accelerate) |
| `kFade` | linear | opacity only |

Springs. A spring has no fixed duration: it settles when it settles. It is
turned into a `gfx::LinearTimingFunction` with 30 samples, and the
duration is where it comes within 0.5% of the target: about 250 ms for
breeze and gust, 300 ms for calm.

| Token | Stiffness | Damping | Damping ratio | Feel |
|---|---|---|---|---|
| `kBreeze` | 760 | 44 | 0.8 | soft, barely any overshoot (≈1.5%, default) |
| `kGust` | 1200 | 48 | 0.69 | lively, small overshoot (≈5%) |
| `kCalm` | 600 | 49 | 1.0 | critically damped, no overshoot |

The names follow the wind of the name: breeze, gust, calm.

### 2. Rules

- **Compositor first.** Animate only transform and opacity, on layers.
  Bounds animations are allowed only where Chromium's layout needs them
  (for example the width of tabs), and must stay ≤ `kMedium`.
- **Interruptible.** A new action starts from where the current animation
  is, never from the start: a tab closed while opening, a menu closed while
  opening.
- **Exits are faster than entrances** (`kQuick` vs `kShort`), so the
  interface never waits for an animation to finish.
- **Reduce motion.** With the Windows setting "Show animations" off, or the
  Elvind setting set to *Reduced*, movement becomes instant. Fades of up to
  100 ms remain, so changes are still visible. A third choice, *Off*,
  removes the fades too.
- **Budget.** At 60 Hz, a choreography may not drop frames on the reference
  PC. At 120 Hz, at most 1% of frames may be dropped. Every choreography
  has an automated test that runs it with `ui::AnimationThroughputReporter`
  and fails above its budget.

### 3. The first choreographies

1. **Open a tab.** The new tab appears at its place in the strip. Its width
   grows from 0 (`kMedium`, `kBreeze`). Its title and icon slide in 6 px
   from the left with a fade (`kShort`, `kEnter`). The tabs to its right
   move over with the same spring.
2. **Close a tab.** The tab fades and shrinks (`kQuick`, `kExit`). Its
   neighbours close the gap with `kBreeze`. When the mouse is on the tab
   strip, the remaining tabs keep their width until the mouse leaves, as in
   Chrome, so the next close button stays under the pointer.
3. **Suggestions of the address bar.** The address bar widens to the right
   (already in place) with `kMedium`, `kStandard`. The suggestions drop
   from 6 px above with a fade (`kShort`, `kEnter`). Each row is delayed
   12 ms after the one before, for the first 6 rows only. Closing is a
   single fade (`kQuick`).
4. **Menus and bubbles** (app menu, shield panel, padlock panel). They grow
   from their anchor, from scale 0.96 with a fade (`kShort`, `kEnter`), and
   leave with a fade (`kQuick`, `kExit`).

The next steps, after these, will be page transitions (back and forward
with the touchpad), side panels and the vertical tab bar.

### 4. Code

- `browser/motion/`:
  - the tokens;
  - `Spring` (a spring turned into a `gfx::LinearTimingFunction`);
  - helpers that start a `views::AnimationBuilder` from a token;
  - the reduce-motion setting.
- **Settings > Appearance:** "Animations: full / reduced / off".
- **Feature `ElvindMotion`:** on by default. With
  `--disable-features=ElvindMotion`, Chromium's own animations come back,
  for comparison.
- **Preview:** an interactive page that plays these tokens and
  choreographies, for tuning them before any C++ is written.
- **Patches:** small, at the points where Chromium starts each animation
  (tab strip, omnibox popup, bubble show and hide).

## Consequences

- Every new animation uses tokens from this file. Changing how all of
  Elvind feels takes one edit.
- The tab strip keeps Chromium's layout. Elvind changes its timing and adds
  layer effects; it does not rewrite the strip.
- Each choreography needs a throughput test, so the interactive UI tests
  have to build and run on the build machine.
- The numbers above are a starting point, to be tuned on screen with David
  before they are fixed.

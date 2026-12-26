# 12. Top bar layouts and appearance options

Date: 2026-12-17. Status: accepted (David, 2026-12-12 and 2026-12-13);
built on branch `feat/motion-switches`, except where noted.

## Context

David wants every part of the top bar to be adjustable, while the look
Elvind has now stays the default. Chromium has one layout: tabs on top, the
address bar on the row below. Elvind already puts the address bar and the
tabs on one row (`single-row-top-bar.patch`).

## Decision

*Settings > Appearance* gets these choices:

- **Barra in alto** (`elvind.toolbar.layout`):
  - search and tabs on one row (default);
  - the address bar on its own row, aligned left (default since 2026-12-24,
    before it was centre), centre or right
    (`elvind.toolbar.address_bar_alignment`), with the tabs on the row below.
  With vertical tabs the address bar has the same width and the same choice of
  alignment; before, it took the whole row. Centre is the centre of the window.
  The empty parts of the row move the window.
- **Posizione schede**: horizontal (default) or vertical. Vertical uses
  Chromium's vertical tab strip, with a column of four kinds
  (`elvind.tabs.vertical_mode`, previews "Schede in verticale"):
  - as wide as the longest title or group name on show, from 126 to 310 px.
    It widens at once and narrows only when nothing has changed for half a
    second and the pointer is not on the column; it waits while a tab is
    dragged. Its edge cannot be dragged;
  - fixed width, set by dragging its edge, from 126 to 400 px. The edge never
    closes the column, and a double click puts back 240 px. The width is kept
    in `elvind.tabs.vertical_fixed_width`, apart from that of the other modes;
  - icons only, opening over the page on hover (default);
  - icons only, always (`3`, David, 2026-12-24): nothing opens it, neither
    the mouse, nor the keyboard, nor a drag, and the button and the menu
    items that open it go away. The titles are in the tab preview.
  The column can be on the left (default) or on the right
  (`elvind.tabs.vertical_side`); on the right it starts under the top bar,
  away from the window buttons, its edge to drag is on its left and it
  opens over the page toward the left. Switching side, the column slides
  out of one side and in from the other. The address bar running the whole
  width above the column, seen in the previews, is dropped (David,
  2026-12-17).
- **Tabs**: width (Chromium's, adaptive to the title, icons only), close
  button, site icon, title, corner radius. They work in every layout.
- **Bookmarks bar**: always visible (default), shown on hover, or removed;
  corner radius of its buttons; saved tab groups in the bar off by default.
- **Address bar**: width at rest and when in use, corner radius; icon
  corner radius; side panel button off by default.
- **Startup**: continue where you left off.

Whatever a setting adds to the bar or removes from it appears or goes
with an animation that moves its neighbours, never at once (ADR 10).

### Contrast (2026-12-24)

- In every layout the row of the address bar has the colour of the frame, the
  same as behind the window buttons and in the vertical tabs column. Only the
  tabs and the address bar stand out, and both have the fill of the active
  tab. Before, vertical tabs used Chromium's toolbar colour for both row and
  address bar, so the address bar could not be seen.
- Between that fill and the row the contrast is the same in every layout, in
  active and inactive windows and in incognito: 1.7 in dark, 1.5 in light. It
  is made in the colour mixers (`chrome_color_mixers.cc`), not in the layouts.
  In dark the fill gets lighter; in light it is white already, so the row gets
  deeper. Themes chosen by the user and Windows high contrast are left alone.
- To compare: `--disable-features=ElvindFrameColorTopBar` and
  `--disable-features=ElvindTopBarContrast`.

### The column and the bookmarks bar, both on hover (2026-12-24)

The two never share a place on the screen. The bookmarks bar ends where the
closed column begins, on either side, and the open column is in front of it, as
it is in front of the page; the bookmarks do not move sideways. The pointer
over the column does not open the bar or keep it open.

With vertical tabs the bar opens from the row of the address bar only, also
when "tabs below" stays chosen for when the tabs are horizontal again.

### The tab preview beside the column (2026-12-24)

With vertical tabs the preview of a tab or of a group opens beside the
column toward the page, level with the pointer, and never over the tabs. It
follows the pointer up and down only.

The menu of a group opens there too, level with its chip, and so does its small
label: one distance, 6 px, for all of them (`browser/tabs/beside_column.h`).

### Tab groups in the column (2026-12-24)

- In a column of icons a group is a square chip in its colour, 28 px, on the
  axis of the icons of the tabs, with the first letter of its name (or the
  emoji it starts with) or the icon chosen for it. One line in the same colour
  runs from the top of the chip to the end of the last tab of the group, always
  on the left, also with the column on the right. When the group closes it
  shortens with the tabs, down to the height of the chip.
- The fill of a tab, active, selected or under the pointer, and the outline of a
  pinned one are squares of the same 28 px. The tab itself is still 32 px wide
  and 30 high (32 if pinned) for the pointer, so no row moves; the fill grows to
  all of it while the column opens. Split tabs have two squares; a pinned pair
  has one outline, as wide, around both.
- The number of tabs of a closed group is on the corner of the square. Under
  the pointer a small label beside the column has the whole name and the
  number of tabs.
- While the column opens the chip only widens: the letter stays where it is and
  the rest of the name comes in after it; with an icon, the name comes in after
  the icon. The chip has the same height at every width, so no tab moves up or
  down. A column that is always wide looks like the open one.
- The icon is chosen in the menu of the group, under the colours: "Initial",
  the default, or one of 24 [Lucide](https://lucide.dev) icons (0.460.0, ISC,
  `browser/third_party/lucide`). With horizontal tabs it comes before the name.
- The icon is kept in the saved group, so it is still there after a restart,
  when a saved group is opened again, and in another window. In incognito it
  lasts as long as the group.
- With sync it goes to the other devices with the name and the colour (David,
  2026-12-25): a field of our own in Chromium's format for synced groups
  (`elvind_icon`). The last change wins. The icons chosen before, kept in the
  pref `elvind.tabs.group_icons`, move into their groups at the first start.
- To compare: `--disable-features=ElvindVerticalGroupChips`.

### Motion and buttons in the column (2026-12-24)

- The tabs of the column move as those of the horizontal strip: ADR 10,
  "Vertical tabs".
- In a column of icons the new tab button looks like a square of 28 px, as
  the tabs and the groups. It is still clicked in all of its 32 px, and its
  shape grows to them while the column opens.

### Centred, square, and back to the default (2026-12-25)

- **Text of the address bar**: in a bar of 28 px its box was 18 px high, less
  than the height of the font (19), and the text stood 1 px below the centre.
  The box is now as high as the font needs. Capital letters are centred in the
  bar, as in Brave and Helium.
- **Icons only, in the row**: the visible part of a tab is a square of 28 px,
  pinned tabs included; the site icon, the X that takes its place and the
  sound icon are at its centre. The gaps between tabs do not change.
- **Right click on the X** (David, 2026-12-26): it opens the menu of the tab, in
  every layout and width. With icons only the X covers nearly all of the active
  tab, and that click did nothing.
- **Back to the default**: a small arrow before each slider and menu of
  *Settings > Appearance* that Elvind adds, and before font size and page zoom,
  shows only while the value is not the default one (`elvind-reset-button`).
  Its place is always kept. The defaults are read from the prefs. Theme, new
  tab page, switches and position of the tabs do not have it.
- **Bookmarks bar**: "Show on mouse hover" is also in the menus of the bar and
  of the window, with the order and the names of Settings. Ctrl+Shift+B pins a
  bar that shows on hover; pressed again, the bar shows on hover as before.
- **From the row to the column and back**: ADR 10, "Tabs move to the side".
- **Buttons that come and go** (2026-12-26): one movement for each, in 300 ms,
  with what goes with it (the bar beside the shield). The room between its two
  neighbours goes straight from what the row gives without the button to what
  it gives with it, both asked to the layout before the start, so no icon
  goes back or jumps at the ends (`browser/toolbar/appear.cc`).
- **The first row is the same in every layout** (2026-12-26): same height, same
  distances between the buttons, same 8 px before the window buttons. Going from
  the row to the column moves only the address bar and what the column on the
  left pushes.
- **From the column to another row** (2026-12-26): the tabs unroll in the row
  just chosen, never in the one they had before. A layout chosen while they are
  still moving is reached from there, once they have arrived.

## Consequences

- The tab strip and the toolbar are laid out by Elvind code in several
  places (`top-bar-layout.patch`, `vertical-tabs-modes.patch`); every
  Chromium update needs a check of these patches.
- Each new option must be tried in all three layouts.

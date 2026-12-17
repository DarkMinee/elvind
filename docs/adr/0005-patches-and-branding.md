# 5. How Elvind changes Chromium: patches and branding

Date: 2026-12-08. Status: accepted.

## Context

Elvind is Chromium plus our changes. Chromium releases a new version about
every four weeks, so every change has to be easy to re-apply and easy to
review. Phase 2 needs the first changes: the name, the icon, a profile folder
of its own, and a more compact top bar.

## Decision

`scripts/apply-patches.ps1` turns an unmodified Chromium checkout into Elvind
in three steps, and can undo them (`-Revert`):

1. **Patches** (`patches/`), applied in the order of `patches/series`. One
   patch per Chromium file, each starting with the reason it exists.
2. **Icons**, copied over Chromium's as listed in
   `branding/chromium-files.txt`. Binary files are copied, not patched.
3. **The product name in the string files**, by `branding/rebrand.py`.
   About 950 "Chromium" in the English strings and many more in 81
   languages: a patch would be huge and break at every update. The script
   also recomputes the translation ids with Chromium's own tool (grit),
   because each translation is matched to the English text by a hash of that
   text; a plain search-and-replace would lose every translation.
   Since 2026-12-17 it also renames "Chrome" in the texts people read (menus,
   settings, messages: about 500 more), but not "Google Chrome" (the other
   browser), the Chrome Web Store, ChromeOS, Chromebook, Chromecast, Chrome
   Enterprise, Chrome Remote Desktop and the Chrome Root Store, which are
   Google's products. "The Chromium Authors" and the About page's credit to
   the Chromium open source project stay: Chromium's licence asks for them.

The first patches:

| Patch | Why |
|---|---|
| `branding-product-name` | Name and company in file properties and installer |
| `install-modes-own-identity` | Own profile folder `%LOCALAPPDATA%\Elvind`, own app names and GUIDs: Elvind and Chromium can run side by side |
| `compact-top-bar` | Step 1 of the compact top bar: tabs, buttons and address bar 28 px instead of 34 |
| `single-row-top-bar`, `toolbar-tabs-gap(-h)` | Step 2: tabs and toolbar on one row. The toolbar spans the row (back, forward, reload, address bar at the start; extensions, profile and menu at the end) and the tabs go in the gap it leaves after the address bar. The toolbar paints no background there, so the frame shows through (the same as behind the window buttons); the tabs are as tall as the address bar and centred with it. The address bar has a width chosen in Settings and widens, with an animation, while it is in use |
| `address-bar-look(-h)`, `address-bar-widen-on-click` | On the single row the address bar has the active tab's colour, the corner radius chosen in Settings (0–14 px, 6 by default like the tabs) and no focus ring or border; it widens only when clicked, with Ctrl+L or after typing, not when the browser focuses it on an empty new tab. The first tab is as far from it as tabs are from each other |
| `omnibox-popup-flush` | The suggestions open right under the address bar, as wide as it and with its corners; with the icon kept in place, opening them only widens the address bar to the right |
| `icon-corners-*` | Icon buttons (toolbar, tab row, address bar, tab close) have the corner radius chosen in Settings (0–14 px, 6 by default) instead of being round |
| `tab-switch-no-address-bar-focus` | Coming back to a tab gives focus to the page, not to the address bar; what was typed there stays |
| `flat-active-tab` | The active tab has the same rounded shape as the others, filled, without the extension joining it to the toolbar; the corner radius is chosen in Settings (0–12 px, 6 by default) |
| `tab-search-at-end` | When the tab search button is turned on, it sits at the end of the tab row, before extensions, profile and menu |
| `tab-strip-prefs` | No tab search button in the tab row unless turned on in Settings (Ctrl+Shift+A still works); registers the tab appearance and address bar prefs |
| `tab-appearance-*` | Settings > Appearance chooses tab width (standard, fit the title up to 240 px, icons only, custom 60–400 px), close button under the mouse (default) or always, icon and title (at least one), corner radius, address bar width, width while in use and corner radius |
| `default-search-duckduckgo`, `translate-off-by-default`, `degoogle-disabled-features`, `signin-off-by-default`, `settings-no-ai-page` | De-Google (ADR 8) |

## What stays "Chrome" or "Chromium", and why

- The user agent (`Chrome/158...`) and the browser brands sites read:
  sites check them to decide what works, as in Brave and Edge.
- Names inside the browser that people do not see: `chrome.dll` and the other
  DLLs, `chrome_proxy.exe`, internal ids, settings keys.
- The internal pages' real address is still `chrome://`: the address bar shows
  `elvind://` (patch `elvind-scheme`) and both can be typed.
- The browser itself is `elvind.exe` (patch `executable-name`), like
  `brave.exe` and `msedge.exe`.

## The compact top bar

Inspired by Helium's "compact" layout (tabs and toolbar on a single row).
Elvind does not copy Helium's code: it writes its own version, starting from
Chromium's code (BSD licence), so Elvind's licence (MPL-2.0) stays simple. Step 1 only reduces heights and padding; step 2 puts
tabs and toolbar on one row, with menu and profile at the far end as in
Brave. In windows too narrow for both, the usual two rows come back.

Each change can be turned off for comparison with
`--disable-features=ElvindSingleRowTopBar`, `ElvindFlatActiveTab`,
`ElvindNoOmniboxFocusRing` or `ElvindFlushOmniboxPopup`.

## Consequences

- Updating Chromium: change `CHROMIUM_VERSION`, fetch, run
  `apply-patches.ps1`; a patch that no longer applies stops the script and
  is fixed by hand.
- Each change to a patch, an icon or the name needs only an incremental build.

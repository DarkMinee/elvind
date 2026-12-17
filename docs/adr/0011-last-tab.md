# 11. Closing the last tab does not close the browser

Date: 2026-12-11, updated 2026-12-17. Status: accepted (David, 2026-12-10);
built on branch `feat/motion-switches` (2026-12-16).

## Context

In Chromium, closing the last tab of the last window quits the browser.
David finds this annoying. Firefox and Vivaldi offer an option to keep the
window open.

## Decision

- If only **one tab is left in the browser** and it is not the New Tab page,
  closing it opens the New Tab page in its place (the tab turns to dust and
  the New Tab page comes into focus, see ADR 10).
- If the last tab of the browser **is** the New Tab page, its close button
  fades out and stays hidden (David, 2026-12-16), and Ctrl+W does nothing
  there. The button comes back, on every tab, as soon as a second tab opens.
- The browser closes with the window's close button or Ctrl+Shift+W.
- The rule counts tabs in the whole browser, not in one window: closing the
  last tab of a window while other windows are open closes that window.
- In an **Incognito** window, closing the last tab closes the window.
- Setting *Settings > Appearance*: "Tieni aperto il browser quando chiudi
  l'ultima scheda" (pref `elvind.tabs.keep_window_open`), **on by
  default**; off gives Chromium's behaviour. No feature flag: the setting
  is enough.

## Consequences

- A small patch where the tab strip decides to close the window when its
  last tab closes (`TabStripModel` / `Browser::TabStripEmpty` path).
- The tab close button must support a hidden state that keeps the tab's
  layout stable.

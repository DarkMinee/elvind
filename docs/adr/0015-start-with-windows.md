# 15. Start with Windows

Date: 2026-12-25. Status: accepted (David, 2026-12-25: a switch in Settings,
off by default).

## Context

Measured on David's PC, Brave seemed to open faster because Windows starts it
at login, so it is already in memory. With both browsers closed the times are
close (242 ms Elvind without PGO, 227 ms Brave); with both in memory Elvind's
window opens in 117 ms and Brave's in 134 ms.

## Decision

Settings > System has "Start Elvind with Windows" (Local State pref
`elvind.startup.start_with_windows`, Windows only). Off by default: a browser
that stays in memory without saying so is not acceptable. While it is on
(`browser/startup`, `start-with-windows.patch`):

- Chromium's `StartupLaunchManager` registers Elvind for the user's login with
  `--no-startup-window`. The entry is called `ElvindAutoLaunch_...`; the
  uninstaller already removes it, and Windows' own list of startup apps can
  still turn it off. As in Chromium, nothing is written when Elvind runs with
  `--user-data-dir`.
- Elvind stays in memory when its last window closes, together with the
  profile of the last window opened. Exit in the menu still quits, and turning
  the switch off lets Elvind quit with its last window again.
- A launch that opens no window for another reason (for example, one that
  only does a job from the command line) does not stay in memory.
- An update can still be applied: Chromium restarts a browser without windows
  by itself when a new version is waiting.

There is no icon next to the clock: the text under the switch says how to quit.

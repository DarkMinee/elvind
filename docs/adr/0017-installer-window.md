# 17. The installer's own window

Date: 2026-12-25. Status: accepted (David, 2026-12-25, from a clickable
preview), tried on Windows 11 for one user and for all users.

## Context

Opened with a double click, the installer asked where to install Elvind with a
standard Windows dialog, then showed nothing until the browser opened. The
alternatives were a silent installer like Brave's, which has no choices, and a
classic guided one, with many clicks.

## Decision

One window of our own (`browser/installer_window`): one click installs, and
the rest is in Options, which unroll. The logo's gusts grow with the progress,
then the window blurs away and Elvind opens. It follows Windows' light or dark
theme and language (English, Italian, Spanish, French, German, Brazilian
Portuguese). Over an Elvind already installed it only offers to update it.

| Option | At first | Where it goes |
| --- | --- | --- |
| Just me / all users, folder | just me, `%LOCALAPPDATA%\Elvind` | setup's `--system-level`, `--install-dir` (ADR 13) |
| Desktop, Start menu | on | `--installerdata`, `distribution` |
| Open Elvind when done | on | the window itself |
| Start with Windows | off (ADR 15) | Local State; Elvind registers itself when it starts, so if it isn't to open when done, the window starts it with `--no-startup-window` |
| Update automatically | on | Local State |
| Language | Windows' | Local State |

How it works:

- `mini_installer.exe` has no C++ library, so the window is in `setup.exe`
  (Direct2D and DirectWrite, which Windows has: nothing to download or ship).
  Without switches, `mini_installer.exe` starts it with `--elvind-window`
  (`installer-window-start.patch`, `installer-window.patch`).
- To install, the window runs `mini_installer.exe` again with the choices as
  switches, as administrator for all users. So there is one way to install,
  the same that updates and scripts use, and the window never has
  administrator rights.
- That `setup.exe` posts its stages to the window given in
  `--elvind-progress-window` (`installer-window-progress.patch`). The result
  is its exit code.
- The settings go in Local State only if they were changed, keeping what is
  already in the file; if the file can't be read, it is left alone.

Limits:

- Windows lets nobody pin to the top of the Start menu: Elvind is among the
  apps and in the search.
- No icon on the taskbar: Chromium's code for it uses an interface Microsoft
  doesn't document, and on Windows 11 it reports success while no icon appears
  (tried with real installations, 2026-12-26). Options says how to add it by
  hand from the Start menu.
- The settings in Local State are of the person who installs, also when Elvind
  is installed for all users.
- The window works with the keyboard, but a screen reader only gets its title:
  the text is drawn, and there is no UI Automation yet.
- Default browser, import and passwords stay in the first run (ADR 14).
- Uninstalling leaves the unused `ElvindPDF` class in the registry, as
  Chromium does (crbug.com/40384442).

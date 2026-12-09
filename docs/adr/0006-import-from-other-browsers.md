# 6. Import from other browsers

Date: 2026-12-08. Status: accepted.

## Context

Nobody starts with an empty browser: whoever switches to Elvind wants their
bookmarks, history and passwords. Chromium's importer on Windows reads only
Firefox, the old Internet Explorer, the old (pre-Chromium) Edge and
bookmarks HTML files. It does not read Chrome, the new Edge, Brave, Opera or
Vivaldi, which is where most people will come from.

## Decision

Elvind adds one importer for the browsers built on Chromium. They all keep a
profile in the same format, so one importer covers them all:

| Browser | Profile folder |
|---|---|
| Google Chrome | `%LOCALAPPDATA%\Google\Chrome\User Data` |
| Microsoft Edge | `%LOCALAPPDATA%\Microsoft\Edge\User Data` |
| Brave | `%LOCALAPPDATA%\BraveSoftware\Brave-Browser\User Data` |
| Vivaldi | `%LOCALAPPDATA%\Vivaldi\User Data` |
| Opera | `%APPDATA%\Opera Software\Opera Stable` |

Each profile listed in `Local State` appears in Settings → Import, next to
Firefox. What is imported, in order of work:

1. bookmarks (`Bookmarks`, JSON);
2. history (`History`, SQLite, copied first because the browser may be open);
3. search engines (`Web Data`);
4. passwords (`Login Data`), when the encryption allows it: Windows protects
   them per user, and recent versions of some browsers add a key bound to
   their own app that other programs cannot read (format "v20"). Those are
   skipped; the user can export them to a CSV file from the other browser
   and import that file (Chromium already can). After the import, the
   dialog counts them and says so, with a button to the page that imports
   such a file and, below, a few separate password managers to install
   from the Web Store instead (Bitwarden, Proton Pass, 1Password,
   KeePassXC).

Firefox keeps Chromium's existing importer.

The code lives in `browser/` (copied to `chromium/src/elvind`); the patches
only add the new browser type to Chromium's lists. Brand names (Chrome,
Edge…) are not translated, so no new strings are needed for them.

Later: an import screen at first start, with its own animation.

## Consequences

- Each browser changes its format from time to time: the importer must be
  tested against the current version of each browser at every Chromium update.
- Nothing is sent over the network: the import happens entirely on the PC.

# 13. Beta build, installer and updates

Date: 2026-12-17. Status: accepted (David, 2026-12-17: PGO build for the
first beta with Google's profiles; installer for this user or for everyone;
automatic updates; version numbers; first beta unsigned, signing to be
requested afterwards).

## Context

The first beta has to be something people can download from GitHub,
install and forget: it must be as fast as Brave, install without
administrator rights, and keep itself up to date. Google's updater (Omaha)
is not available to Chromium builds.

## Decision

**Build** (`scripts/build.ps1 -Config Beta`, folder `out\Beta`):

- Chromium's official build (`is_official_build`, ThinLTO), no debug symbols.
- Profile-guided optimization (`chrome_pgo_phase = 2`) with the profiles
  Google publishes for each Chromium version, for the browser and for V8's
  built-in functions. `scripts/fetch-pgo-profiles.ps1` downloads them and
  checks them against Cloud Storage's MD5. This is how Brave builds its
  releases (brave-core `build/commands/lib/buildArgs.ts`): official build,
  upstream PGO profiles, no extra compiler or CPU flags.
- No AVX2 or other newer CPU instructions for now: a few percent faster on
  media, but Elvind would not start on older or cheaper processors. A second
  AVX2 build can come later.

**Installer**: Chromium's `mini_installer.exe` with Elvind's identity
(ADR 8, `install-modes-own-identity.patch`), with shortcuts and an entry in
Windows' installed apps. Opened with a double click it asks (in Italian or
English, after Windows' language) where to install it
(`installer-scope-choice.patch`):

- just for me: `%LOCALAPPDATA%\Elvind\Application`, no administrator rights;
- for everyone: it runs itself again as administrator with
  `--system-level` (`%ProgramFiles%\Elvind\Application`), then starts
  Elvind as the user, not as administrator;
- just for me, in a folder of my choice (David, 2026-12-19; from .10702):
  `<folder>\Elvind\Application`, on a local NTFS disk where the user can
  write. The profile stays in `%LOCALAPPDATA%\Elvind\User Data`, updates stay
  in the chosen folder, and an Elvind already installed is not moved (the
  choice is not offered). Not offered for everyone either: Windows services
  that run as SYSTEM start from there, so it has to be a folder only
  administrators can change; and Chromium recognizes an installation for
  everyone by its being in Program Files.

`scripts/package-beta.ps1` names it `Elvind_<version>_installer.exe` and
writes its SHA-256 next to it, the two files of a release.

**Updates** (`browser/updater`, `updater.patch`), Windows only, installed
copies only (not a build run from its build folder). For an Elvind
installed for everyone, Windows asks for administrator rights when an
update installs.

- A minute after start and then once a day, Elvind reads the list of
  releases of `DarkMinee/elvind` from the GitHub API (no cookies, nothing
  about the user). Drafts are skipped; the highest version above the one
  running wins.
- It downloads the release's installer and its `.sha256`, checks the
  installer against it, and runs it with `--do-not-launch-chrome`. The new
  version is installed next to the one in use and replaces it at the next
  restart; Chromium's own upgrade detector then offers the restart in the
  menu.
- *Settings > About Elvind* shows the state (checking, downloading with its
  percentage, ready to restart with the Restart button, up to date, failed)
  and has the switch "Aggiorna Elvind automaticamente" (Local State pref
  `elvind.updater.enabled`, on by default). The link to Google's help on
  update errors is hidden.
- Each update is the full installer for now (~130 MB). Differential
  updates, a few MB each, are planned after the beta.

**Version numbers** (`version-elvind-release.patch`): the installer never
reinstalls the same version, so each Elvind release needs a higher number
even when Chromium does not change. The last number is Chromium's patch ×
100 + the Elvind release: Chromium 158.0.8127.107 → 158.0.8127.10701, then
.10702, … Websites only see the first number.

**Signing**: the first beta is unsigned, so Windows SmartScreen warns on
the first run. Afterwards a signature is to be requested (David): SignPath
Foundation signs open-source projects for free, with the repository public
under an open-source licence.

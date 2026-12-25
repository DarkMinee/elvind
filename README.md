# Elvind Browser

**A light, fast web browser where motion is a first-class feature.**

Elvind is a Chromium-based browser focused on smooth, purposeful animations
without giving up speed. It is built the way Brave is built: our own code lives
in this repository, and Chromium is changed only through a small set of
well-documented patches.

> Status: **phase 1, foundations.** There is nothing to download yet.

## The name

**Elvind** joins two words:

- **El-**, from *elio* / *helium*, the lightest gas after hydrogen: lightness;
- **vind**, from Old Norse *vindr*, "wind", a word still alive in Swedish,
  Danish and Norwegian.

Together: **"a wind as light as helium"**. That is the idea of the browser:
it moves fast and fluidly, without weight, and its animations are how it
breathes. It is pronounced **EL-vind**, with the stress on the first syllable.

*In italiano:* Elvind unisce *elio* (leggerezza) e il norreno *vindr*
(vento): "un vento leggero come l'elio".

## The icon

<img src="branding/icon/png/elvind-128.png" alt="Elvind icon" width="96" height="96">

**Raffica** ("gust"): three gusts of wind that form the E of Elvind. The two
outer lines are the wind (*vind*); the middle line is helium (*El-*), in the
violet of helium's glow in a discharge tube. Details in
[ADR 4](docs/adr/0004-logo.md).

## Goals

- **Motion as a feature.** Tabs, address bar, panels and page transitions
  animate on Chromium's GPU compositor, at 60 fps or more, and respect the
  system "reduce motion" setting.
- **Speed first.** Animations must never slow browsing down: every animation
  has a performance budget that is checked automatically.
- **Private by default.** Built-in ad and tracker blocking, no unnecessary
  network requests.
- **Everywhere, step by step.** Windows first, then Android, then Linux and
  macOS. iOS will be a separate app on WebKit, because Apple requires it.

## Roadmap

1. **Foundations** — repository, license, scripts that fetch Chromium at a
   pinned version. Goal: unmodified Chromium builds on a Windows PC.
2. **Our own Chromium** — name, icons, compact top bar, import from other
   browsers (Chrome, Edge, Brave, Opera, Vivaldi, Firefox), privacy patches,
   Windows installer.
3. **Speed** — built-in ad and tracker blocking
   ([ADR 9](docs/adr/0009-adblock.md)), benchmarks against other
   Chromium browsers.
4. **Motion** — motion tokens and the first choreographies (tabs, address bar,
   panels), with automated dropped-frame tests.
5. **Updates and public beta**, then sync between devices with end-to-end
   encryption ([ADR 7](docs/adr/0007-sync.md)).
6. **Android.**

## Repository layout

```
CHROMIUM_VERSION   exact Chromium version we build on
browser/           our browser code, mounted into chromium/src/elvind
components/motion/ motion tokens, choreographies, gestures
patches/           minimal changes to Chromium files, one patch per file
branding/          name, icons, logo
scripts/           fetch Chromium, apply patches, build
rust-crates.txt    Rust crates added to Chromium (downloaded, sha256-checked)
ublock-origin.txt  uBlock Origin release the ad blocker's scriptlets come from
docs/adr/          architecture decisions, one per file
```

Chromium itself is **not** stored here: the scripts download it (tens of GB)
with Google's official tools.

## Building (Windows)

Requirements, from the
[Chromium Windows build instructions](https://chromium.googlesource.com/chromium/src/+/HEAD/docs/windows_build_instructions.md):
Windows 10 or newer, at least 100 GB free on an NTFS SSD, 16 GB of RAM or more
recommended, Visual Studio 2026 with "Desktop development with C++" and
"MFC/ATL support", and the Windows 11 SDK listed in those instructions,
with "Debugging Tools for Windows". Visual Studio and the SDK may be installed
on any drive: `scripts\toolchain.ps1` finds them and tells the build where they are.

```powershell
# From a PowerShell window, in a folder with enough free space:
.\scripts\fetch-chromium.ps1   # downloads depot_tools and Chromium (hours)
.\scripts\apply-patches.ps1    # turns Chromium into Elvind: patches, icons, name
.\scripts\build.ps1            # builds Elvind (hours the first time)
```

The first fetch and build take several hours. After changing `patches/` or
`branding/`, run `apply-patches.ps1` and `build.ps1` again: only what changed
is rebuilt. `apply-patches.ps1 -Revert` gives back an unmodified Chromium.

The browser keeps its profile in `%LOCALAPPDATA%\Elvind\User Data`, separate
from Chromium's.

## License

Elvind's own code is licensed under the [Mozilla Public License 2.0](LICENSE).
Chromium and the third-party code it includes keep their own licenses.
The patches in `patches/ungoogled-chromium/` come from
[ungoogled-chromium](https://github.com/ungoogled-software/ungoogled-chromium)
and keep its BSD 3-Clause license (`patches/ungoogled-chromium/LICENSE`).
The icons of the tab groups in `browser/third_party/lucide/` come from
[Lucide](https://lucide.dev) and keep its ISC license
(`browser/third_party/lucide/LICENSE`).

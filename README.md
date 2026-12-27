<div align="center">

<img src="branding/banner.png" alt="Elvind: a wind as light as helium" width="840">

<h3>A fast, clean web browser where motion is part of the design.</h3>

<a href="https://github.com/DarkMinee/elvind/releases/latest"><img src="branding/download-button.png" alt="Download for Windows" width="240"></a>

[![Version](https://img.shields.io/github/v/release/DarkMinee/elvind?include_prereleases&label=version&color=0E1726)](https://github.com/DarkMinee/elvind/releases)
[![License: MPL 2.0](https://img.shields.io/badge/license-MPL_2.0-0E1726)](LICENSE)
[![Checks](https://github.com/DarkMinee/elvind/actions/workflows/checks.yml/badge.svg?branch=main)](https://github.com/DarkMinee/elvind/actions/workflows/checks.yml)

[Features](#features) · [Download](#download) · [Privacy](#privacy) · [Roadmap](#roadmap) · [Building](#building-windows) · [Italiano](#in-italiano)

</div>

Elvind is an open source browser based on Chromium. It opens the same sites as
Chrome and installs extensions from the Chrome Web Store, with an interface of its own: a compact top
bar, an ad blocker that is already there, and animations drawn one by one for
tabs, menus and downloads.

> [!NOTE]
> Elvind is in **beta**: it works for everyday browsing, but expect a few rough
> edges. If you find one, please [open an issue](https://github.com/DarkMinee/elvind/issues).

## Features

### Motion with a purpose

- A new tab comes into focus out of a blur; a closed one turns to dust and is
  carried off by the wind.
- Pull a tab down and it stretches like a drop until it lets go and becomes a
  window.
- Downloads and bookmarks fly like comets to the place where you will find them.
- Menus, suggestions and side panels unroll, all with the same timing.
- No bounces and no waiting: every animation can be interrupted, and Windows'
  "Animation effects" setting is respected.

### Room for the page

- Search and tabs on **one compact row**, or the address bar on a row of its own.
- **Vertical tabs**, on the left or on the right: as wide as their titles, at a
  fixed width, or icons only.
- Tab groups with a name, a colour and an icon.
- A **new tab page** with two animated backgrounds, Aurora and Silk, each with a
  night and a day version.
- Tab width, rounded corners, bookmarks bar and address bar can all be adjusted.
- Closing the last tab doesn't close the browser, unless you want it to.

### Your accounts, your devices

- **Sync without an account**: a 24-word code links your devices. Bookmarks,
  passwords, settings, extensions and open tabs are encrypted on your device, so
  the server cannot read them. History is not synced yet.
- **Containers**: tabs of the same window with separate sign-ins, to use two
  accounts of one site side by side. A site can always open in the same container.

Both are off until you turn them on in Settings.

### Ready from the first start

- A **guided first run**: import, theme, background, search engine, shield level.
- **Ads and trackers blocked** without an extension, with
  [adblock-rust](https://github.com/brave/adblock-rust), the engine made by Brave.
  The shield next to the address bar controls each site.
- **Import** from Chrome, Edge, Brave, Opera, Vivaldi and Firefox.
- **Extensions** from the Chrome Web Store.
- **Settings** that are easy to search, with a live preview of how Elvind will look.
- **Automatic updates**, which you can turn off.
- In English, Italian, Spanish, French, German and Brazilian Portuguese.

## Download

**[Download the latest version for Windows](https://github.com/DarkMinee/elvind/releases/latest)**

You need Windows 10 or 11, 64-bit.

1. On the release page, under *Assets*, download the file that ends in
   `_installer.exe`.
2. Open it. Windows may say "Windows protected your PC", because the beta is not
   digitally signed yet: click **More info**, then **Run anyway**.
3. Click **Install**. Under **Options** you can choose the folder, the language and
   whether to install Elvind just for you (no administrator rights needed) or for
   everyone on the PC.

From then on, Elvind looks for a new version once a day and updates itself. To
check your download, compare it with the `.sha256` file next to the installer.

There are no versions for Android, Linux, macOS or iOS yet: see the
[roadmap](#roadmap).

## Privacy

- **Third-party cookies are blocked** by default; the shield can allow them for
  a site.
- **No Google account, Google sync, Google translation or AI features.** Much of
  this work comes from [ungoogled-chromium](https://github.com/ungoogled-software/ungoogled-chromium).
- **No usage statistics or crash reports** are sent.
- **DuckDuckGo** is the default search engine. You can change it.

If you turn on sync, your encrypted data goes through Elvind's own server, whose
code is in [sync-server](sync-server).

What still goes over the network by itself: updates of Elvind (from GitHub), of
the filter lists, of extensions and of a few Chromium components, such as the one
that plays protected video. Some of these come from Google's servers. Google Safe
Browsing gives no warnings in Elvind; a list of known harmful sites, part of the
ad blocker, takes its place in part. The details are in
[ADR 8](docs/adr/0008-degoogle.md) and [ADR 9](docs/adr/0009-adblock.md).

## Roadmap

- [x] Elvind's own Chromium: name, icons, top bar, import, privacy
- [x] Built-in ad and tracker blocking
- [x] Animations for tabs, menus, downloads, bookmarks and permissions
- [x] First public beta, with installer and automatic updates
- [x] Second beta: sync, containers, new tab page, new settings, new installer
- [ ] History sync
- [ ] Digitally signed installer
- [ ] Android
- [ ] Linux and macOS, then iOS

## The name

**Elvind** joins **el-**, from *elio*, Italian for helium, the lightest gas after
hydrogen, and **vind**, from Old Norse *vindr*, "wind", a word still alive in Swedish, Danish
and Norwegian. Together: **a wind as light as helium**. It is pronounced
**EL-vind**, with the stress on the first syllable.

The icon is called *Raffica*, "gust": three gusts of wind that form an E. The one
in the middle is helium, in the violet of its glow in a discharge tube
([ADR 4](docs/adr/0004-logo.md)).

## In italiano

Elvind è un browser open source basato su Chromium: veloce, pulito e con
animazioni curate una per una. Blocca da subito pubblicità e tracciatori, mette
ricerca e schede su una sola riga (o le schede in verticale) e importa i dati
dagli altri browser. Sincronizza i dispositivi senza account, con un codice di 24
parole, e con i contenitori tiene aperti due account dello stesso sito. È in beta e per ora funziona su Windows 10 e 11.

**[Scarica l'ultima versione per Windows](https://github.com/DarkMinee/elvind/releases/latest)**: nella pagina che si apre, sotto
*Assets*, scegli il file che finisce con `_installer.exe`. Se Windows mostra
"Windows ha protetto il PC", clicca **Ulteriori informazioni** e poi **Esegui
comunque**: la beta non è ancora firmata digitalmente. Poi clicca **Installa**.

## How it is made

Elvind is built the way Brave is: our own code lives in this repository, and
Chromium is changed through small, documented patches. The reasons behind each
choice are in [docs/adr](docs/adr), and the previews from which the animations were
chosen are in [docs/motion](docs/motion).

### Repository layout

```
CHROMIUM_VERSION   exact Chromium version we build on
browser/           our browser code, mounted into chromium/src/elvind
components/motion/ motion tokens, choreographies, gestures
patches/           minimal changes to Chromium files, one patch per file
branding/          name, icons, logo
scripts/           fetch Chromium, apply patches, build
rust-crates.txt    Rust crates added to Chromium (downloaded, sha256-checked)
ublock-origin.txt  uBlock Origin release the ad blocker's scriptlets come from
sync-server/       the sync server (Cloudflare Workers)
docs/adr/          architecture decisions, one per file
docs/motion/       previews the animations were chosen from
docs/benchmarks/   measurements against other browsers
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

The code of a beta is at its tag, for example `git checkout v158.0.8127.10703`.
`main` may be behind it while new work is still being tried on other branches.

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

## Contributing

Bug reports and ideas are welcome in the
[issues](https://github.com/DarkMinee/elvind/issues). For a bug, please add your
version of Elvind (Settings › About Elvind) and the steps to see it again.

## Credits

Elvind stands on the work of [Chromium](https://www.chromium.org/),
[ungoogled-chromium](https://github.com/ungoogled-software/ungoogled-chromium),
[Brave](https://github.com/brave/brave-core) (adblock-rust and the sync protocol),
[uBlock Origin](https://github.com/gorhill/uBlock) and
[EasyList](https://easylist.to/).

## License

Elvind's own code is licensed under the [Mozilla Public License 2.0](LICENSE).
Chromium and the third-party code it includes keep their own licenses.
The patches in `patches/ungoogled-chromium/` come from
[ungoogled-chromium](https://github.com/ungoogled-software/ungoogled-chromium)
and keep its BSD 3-Clause license (`patches/ungoogled-chromium/LICENSE`).
The icons of the tab groups in `browser/third_party/lucide/` come from
[Lucide](https://lucide.dev) and keep its ISC license
(`browser/third_party/lucide/LICENSE`).

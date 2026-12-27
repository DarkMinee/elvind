# 16. Containers

Date: 2026-12-25. Status: plan accepted (David, 2026-12-25); phase 0, the
technical proof, and the first version built and tried on Windows the same day.

## Context

David wants what Firefox calls containers: tabs of the same window with
separate cookies and site data, so that two accounts of one site can be open at
once. History, bookmarks, passwords and extensions stay shared.

## Decision

- Each container is a Chromium `StoragePartition` with a domain of its own,
  `elvind-container-<id>`, so its data is one folder
  (`Storage/ext/elvind-container-<id>`) that can be emptied or deleted alone.
- A tab is in a container because its `SiteInstance` has that partition, fixed
  (`CreateForFixedStoragePartition`). There is no second record of it on the
  tab. Chromium then keeps the partition across every navigation in the tab.
- The code is ours, in `browser/containers`; Chromium is patched only where it
  loses the partition:

| Where | Without the patch |
| --- | --- |
| Window opened with `noopener` (`containers-storage.patch`) | opens outside the container |
| Prerendered page (`containers-storage.patch`) | loads outside it; we turn prerendering off in containers |
| Link in a new tab or window, restart, closed tab opened again, tab put to sleep (`containers-tabs.patch`) | opens outside it |
| Cleanup of unused partitions (`containers-tabs.patch`) | deletes the data of the containers |

- The container of a saved tab is the extra data `elvind_container`, in the
  session and in the list of closed tabs.
- Everything is behind the feature `ElvindContainers`, on by default since David
  tried the first version (2026-12-25). The user still has to turn the
  containers on: see "Switch" below. The folders are protected from the cleanup
  also while the feature is off.

## Phase 0

Four fixed containers and "Open link in container" in the menu of a link, in
Italian only. Start with `--enable-features=ElvindContainers` and a separate
`--user-data-dir`, and open the page of `scripts/containers-test-server.py`.
To check: separate cookies; the links of the page; `elvind://` pages and
extension pages in a tab of a container; restart; closed tab; the folders after
an extension is removed.

Result (Official build, 2026-12-25): all of these passed, and so did a tab put
to sleep and woken up. Tried on a hidden Windows desktop, so nobody has looked
at the menu on a screen yet.

## First version

What David saw and approved is `docs/containers/preview.html` (open it in a
browser): it decides the look, the texts and the behaviour. The rules it does
not show:

- **List of containers.** Kept in the profile preferences: a random id that
  never changes, name (30 characters at most), colour and icon by name, order.
  First start: Personale, Lavoro, Banca, Acquisti, with the ids of phase 0. An
  id is checked before it becomes a folder name (`[a-z0-9-]`, 36 at most).
  Prefs are per profile; in incognito there are no containers.
- **Line on the tab.** The whole line, in the colour of the container. Tabs on
  top: on the upper edge, 2.5 px, 7 px from the sides (the line of the group is
  at the bottom). Tabs in the column, also with icons only: on the right edge,
  3 px, 7 px from top and bottom (the group is on the left). It stretches when
  the tab changes container (0.5 s, `motion.h`; not with reduced motion). It is
  part of the painting of the tab, so it follows drags and the "drop" of ADR
  10. The tooltip and the accessible name of the tab say the container too.
- **Menu of a tab.** "Riapri nel contenitore": the other containers and
  "Nessun contenitore". It opens the same address in the same place, group and
  pinned state, then closes the old tab. The history of the tab does not move
  to the other container. Only for http and https pages and the new tab page.
- **Button for a new tab.** Its context menu offers a new tab in each
  container. A click, and Ctrl+T, open a tab without a container.
- **Menu of a group.** "Nuove schede del gruppo": "Nessun contenitore" or
  "Apri in ...". It holds for every new empty tab that is created in the group;
  a link still opens in the container of its page. Tabs already open, or moved
  into the group, keep theirs. A group made from tabs that are all in the same
  container starts with that one; otherwise with "Nessun contenitore". If the
  container is deleted, the group goes back to "Nessun contenitore". Kept with
  the group, like its icon (ADR 12), and synced with it.
- **Address bar.** Icon and name of the container on the right of the address
  bar; a click opens the menu "Riapri nel contenitore".
- **Settings > Contenitori.** As in the preview: switch, list, name, colour,
  icon, empty, delete, new. Emptying removes all the site data of the container
  and reloads its tabs. Deleting asks first and says how many tabs it closes;
  then it closes them, forgets the container and deletes its folder. If the
  browser stops halfway, the deletion is finished at the next start.
- **Switch.** The containers are off until the user turns them on (David,
  2026-12-25), in Settings or with "Usa i contenitori" in the last step of the
  first run (ADR 14, `containers-welcome.patch`), off there too. While they are
  off nothing shows outside their page in Settings. The first run done again
  has no such switch if they are already on: turning them off can close tabs,
  and Settings says how many. Turning the switch off closes the tabs of the
  containers (after saying how many) and keeps the data. A saved tab whose
  container is off or gone is not opened again: opening it outside its
  container would show the site to the wrong account.
- **"Clear browsing data"** covers the containers too, unless the user turns
  that off in Settings > Contenitori.
- **Temporary container.** "Contenitore temporaneo" in the menus: a partition
  in memory, grey line, gone when its last tab closes and never restored.
- Texts in the six languages Elvind has (it, en, es, fr, de, pt-BR), as in the
  other patches. English: "container"; Italian: "contenitore".

## First version: result

Built and tried on Windows on 2026-12-25 (Official build, still behind the
feature). The rules above were tried with the real browser on a hidden Windows
desktop, tabs on top, in the column and icons only, light and dark; the trials
of phase 0 were repeated and pass. Tried too: the container in the hover card of
a tab, the line with reduced motion (it is whole at once), the option of a group
after a restart. With the feature off no menu, page or folder of the containers
appears. The code is in `browser/containers`, the patches are
`patches/elvind/containers-*.patch`.

Choices made while building, where the preview or the rules left room:

- The option of a group is one row of its editor, "Nuove schede del gruppo",
  with the container in use; a click opens the list. The temporary container is
  not in that list.
- Turning the switch off asks first only if tabs of containers are open. If it
  is turned on again before the browser closes, those tabs come back (address
  and pinned state only).
- "Riapri nel contenitore" replaces the page in its tab. A page that may ask
  before closing, or a sleeping tab, opens beside instead and the old tab then
  closes.
- "Clear browsing data" covers the containers also while the switch is off. The
  removal of the data of one site does not reach them.
- The folder of a deleted container that was in use is emptied at once and
  removed at the next start.
- A temporary container has no shader cache on the disk
  (`containers-storage.patch`): Chromium writes one even for a partition in
  memory.
- **Saved groups.** The container of each tab of a saved group is kept in the
  profile (`elvind.containers.saved_tabs`, by the sync id of the tab), and the
  group opens again with every tab in its own. Synced with the tab (see "Sync").
  It follows the tabs that are added, moved, navigated or reopened in another
  container.
  - A tab whose container is off or gone does not open, also from the menu of
    the saved group, and stays in the saved group; the others open. If none can
    open, nothing opens. This holds with the feature off too.
  - Turning the switch off closes those tabs but keeps them in the saved group.
    Turning it on again opens them in their place if the group is open,
    otherwise they open with the group. Deleting a container closes its open
    tabs as the user would, so an open group loses them.
  - The tab of a temporary container is never opened again from a saved group.
  - A closed window that had only such tabs opens again with a new tab.
  - After a restart the open tabs are paired with the saved ones by container
    and address, not by place: by place, a missing tab would give its page to
    the next one.
- The Italian text names the dialog as Elvind does, "Elimina dati navigazione".

## Rules for sites

"Apri sempre questo sito in Lavoro" (phase 5 of the plan). Built and tried in the
real browser on 2026-12-26.

- **What a rule is.** A site and a container (`elvind.containers.sites`). The
  site is the domain with its subdomains, by the public suffix list with its
  private part (two users of `github.io` are two sites), or the host alone for
  an address or `localhost`. A temporary container cannot have rules. Deleting a
  container removes its rules; while the switch is off they wait.
- **Where.** The last item of the menu in the address bar and of "Riapri nel
  contenitore" of a tab that is in a container; it is ticked while the rule is
  there, and a click removes it. Settings > Contenitori lists the rules, if any, and
  removes them.
- **When it acts.** On the page of a tab of a normal window, before the request
  leaves and again at each redirect (`container_throttle.h`). Links from other
  programs too. A page prepared in advance (prerender) for such a site is thrown
  away, because it would come in without this check.
- **When it does not.** A form that was sent; back, forward, reload and restored
  tabs; a window that talks to the page that opened it (those to sign in); a
  link or an address of the site the tab is on already. A site without a rule
  stays in the container it was opened from, so a sign-in through another site
  works.
- **Which tab.** An empty tab becomes the one in the container: no empty tab is
  left behind. A tab with a page keeps it, and the site opens beside. A page
  that leads there by itself, without a click, or twice in two seconds, is
  replaced: it cannot fill the window with tabs.
- **"Solo per questa volta"** is the choice of another container by hand, from
  the menus: in that tab the rule of that site does not count until it closes.
  There is no item of its own. A tab put to sleep forgets the exception when it
  wakes up, but its page stays where it was.

Not tried yet: prerendered pages, a tab that was put to sleep, a real sign-in
through another site.

## Sync

With the sync of ADR 7, the devices of a chain share the containers (name, color,
icon, place), the rules for sites, the container of each saved group and of its
tabs, and the container of the tabs listed under "Schede di altri dispositivi".
**Cookies, sign-ins and site data never leave the device.** The server does not
change: it sees what it saw before, encrypted.

- **How they merge** (`container_sync.h`). One synced preference,
  `elvind.containers.synced`, with an entry for each container, for each site and
  for the switch, each with the time of its last change. The newer of each entry
  wins, so two devices that each create a container end with both, and the order
  they meet in does not matter. The list, the rules and the switch that this
  device uses stay in their own preferences. `elvind.containers.sync_state` is
  what this device knows: what comes in is merged with it, never taken as it is,
  because Chromium replaces the whole preference.
- **Deletions are remembered**: the entry stays with its time alone. A container
  that was deleted elsewhere goes at once if here it has neither data nor open
  tabs. Otherwise it stays and works, and Settings > Contenitori shows it as
  "Eliminato su un altro dispositivo" with two buttons: delete it here too, or
  keep it, which brings it back on all the devices.
- **The four of the first start** have fixed ids, so they are the same on every
  device. They are sent only once someone changes or deletes them; until then
  each device shows them in its language.
- **What was there before the sync** counts as the oldest change.
- **The switch.** A device where it was never used follows the others when they
  turn it on. It never follows them when they turn it off: that would close tabs
  here.
- **Saved groups and tabs of other devices.** A field `elvind_container` in the
  specifics of Chromium (`containers-sync-groups.patch`,
  `containers-sync-sessions.patch`), as for the icon of the groups. A tab that
  is open stays in the container it is in, and sends it only when it changes
  here: two devices with the same tab in two containers would correct each
  other forever. A closed one opens in the last container any device used.
- A tab of another device whose container cannot be used here opens without one.
- Temporary containers are never sent. A tab of a saved group only says that it
  is in one, so that no other device opens it outside.

Built and tried on 2026-12-26 with two profiles and a local sync server. Not tried
yet: the online server, two computers.

## Not done yet

- The cookies API of the extensions sees only the default partition.
- `<link rel="prerender">` still goes through Chromium's NoStatePrefetch, in
  the default partition.
- `sessionStorage` does not come back after a restart in a container.
- An entry of the closed tabs whose container is gone does nothing.
- The containers have no order that the user can change: they are in the order
  they were created in.

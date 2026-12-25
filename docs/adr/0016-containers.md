# 16. Containers

Date: 2026-12-25. Status: plan accepted (David, 2026-12-25); phase 0, the
technical proof, built and tried on Windows the same day.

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
- Everything is behind the feature `ElvindContainers`, off by default. The
  folders are protected from the cleanup also while it is off.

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

## Not done yet

- "Clear browsing data" and the cookies API of the extensions see only the
  default partition.
- `<link rel="prerender">` still goes through Chromium's NoStatePrefetch, in
  the default partition.
- `sessionStorage` does not come back after a restart in a container.
- If the feature is turned off, saved tabs open again outside their container.
  The real switch has to close them instead.

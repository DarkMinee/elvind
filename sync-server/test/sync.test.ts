// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

import assert from "node:assert/strict";
import { test } from "node:test";
import { authenticate } from "../src/auth.ts";
import { CommitResponseType as C, ErrorType, decodeClientToServerMessage, encodeClientToServerResponse } from "../src/proto.ts";
import { Registry } from "../src/registry.ts";
import { ChainStore, DEFAULT_LIMITS, deviceInfoTagHash, handleMessage, type Limits, removeDevice } from "../src/sync.ts";
import {
  T, clearRequest, commitRequest, decodeResponse, getUpdatesRequest, makeToken, memorySql, specifics,
} from "./helpers.ts";

function newChain(limits: Partial<Limits> = {}, clock = { t: 1_800_000_000_000 }) {
  const sql = memorySql();
  const store = new ChainStore(sql);
  store.create(clock.t);
  const lim = { ...DEFAULT_LIMITS, ...limits };
  const send = (req: Uint8Array) =>
    decodeResponse(encodeClientToServerResponse(handleMessage(store, decodeClientToServerMessage(req), lim, () => clock.t).response));
  return { sql, store, send, clock };
}

const NEW_CLIENT = 9;

test("access tokens: valid, expired, tampered", async () => {
  const now = Date.now();
  const good = await makeToken(now);
  assert.deepEqual(await authenticate(good.header, now), { ok: true, chainId: good.publicKeyHex });

  const old = await makeToken(now - 25 * 60 * 60 * 1000);
  assert.equal((await authenticate(old.header, now)).ok, false);

  const tampered = good.header.slice(0, -6) + (good.header.endsWith("AAAA") ? "BBBB==" : "AAAA==");
  assert.equal((await authenticate(tampered, now)).ok, false);
  assert.equal((await authenticate(null, now)).ok, false);
  assert.equal((await authenticate("Bearer !!!", now)).ok, false);
});

test("a new client gets the permanent folders and a keystore key", () => {
  const { send } = newChain();
  const r = send(getUpdatesRequest([{ type: T.NIGORI }, { type: T.BOOKMARK }], { origin: NEW_CLIENT }));
  assert.equal(r.errorCode, ErrorType.SUCCESS);
  assert.equal(r.pollInterval, 900);
  assert.equal(r.encryptionKeys.length, 1);
  const tags = r.entries.map((e) => e.serverDefinedUniqueTag).sort();
  assert.deepEqual(tags, ["bookmark_bar", "google_chrome_bookmarks", "google_chrome_nigori", "other_bookmarks", "synced_bookmarks"]);
  const root = r.entries.find((e) => e.serverDefinedUniqueTag === "google_chrome_bookmarks")!;
  const bar = r.entries.find((e) => e.serverDefinedUniqueTag === "bookmark_bar")!;
  assert.equal(bar.parentIdString, root.idString);

  // A second NEW_CLIENT request does not create them again.
  const again = send(getUpdatesRequest([{ type: T.BOOKMARK }], { origin: NEW_CLIENT }));
  assert.equal(again.entries.length, 4);
});

test("commit, then another device receives the changes in order", () => {
  const { send } = newChain();
  const first = send(getUpdatesRequest([{ type: T.BOOKMARK }], { origin: NEW_CLIENT }));
  const bar = first.entries.find((e) => e.serverDefinedUniqueTag === "bookmark_bar")!;
  const token = first.markers[0].token;

  const c = send(commitRequest([
    { idString: "c1", parentIdString: bar.idString, version: 0, folder: true, specifics: specifics(T.BOOKMARK, "folder", true) },
    { idString: "c2", parentIdString: "c1", version: 0, specifics: specifics(T.BOOKMARK, "page", true) },
  ]));
  assert.deepEqual(c.commit.map((e) => e.type), [C.SUCCESS, C.SUCCESS]);
  const [folderId] = [c.commit[0].id];
  assert.notEqual(folderId, "c1"); // server ids replace client ids

  const r = send(getUpdatesRequest([{ type: T.BOOKMARK, token }]));
  assert.equal(r.entries.length, 2);
  assert.equal(r.entries[0].idString, folderId);
  assert.equal(r.entries[1].parentIdString, folderId); // "c1" was mapped
  assert.equal(r.entries[1].originatorClientItemId, "c2");
  assert.equal(r.entries[1].originatorCacheGuid, "cache-A");

  // Nothing new afterwards.
  const none = send(getUpdatesRequest([{ type: T.BOOKMARK, token: r.markers[0].token }]));
  assert.equal(none.entries.length, 0);
  assert.deepEqual(none.markers[0].token, r.markers[0].token);
});

test("large downloads come in batches with changes_remaining", () => {
  const { send } = newChain({ maxGetUpdatesBatch: 3 });
  const entries = Array.from({ length: 7 }, (_, i) => ({ idString: `p${i}`, version: 0, specifics: specifics(T.PREFERENCE, `v${i}`) }));
  send(commitRequest(entries));
  const seen: string[] = [];
  let token: Uint8Array | undefined;
  for (let i = 0; i < 5; i++) {
    const r = send(getUpdatesRequest([{ type: T.PREFERENCE, token }]));
    seen.push(...r.entries.map((e) => e.originatorClientItemId!));
    token = r.markers[0].token;
    if (!r.changesRemaining) break;
  }
  assert.deepEqual(seen, ["p0", "p1", "p2", "p3", "p4", "p5", "p6"]);
});

test("updates need the current version; stale ones conflict", () => {
  const { send } = newChain();
  const c = send(commitRequest([{ idString: "a", version: 0, specifics: specifics(T.PREFERENCE, "1") }]));
  const { id, version } = c.commit[0];
  const ok = send(commitRequest([{ idString: id, version, specifics: specifics(T.PREFERENCE, "2") }]));
  assert.equal(ok.commit[0].type, C.SUCCESS);
  assert.ok(ok.commit[0].version! > version!);
  const stale = send(commitRequest([{ idString: id, version, specifics: specifics(T.PREFERENCE, "3") }]));
  assert.equal(stale.commit[0].type, C.CONFLICT);
  const missing = send(commitRequest([{ idString: "nope", version: 5, specifics: specifics(T.PREFERENCE, "3") }]));
  assert.equal(missing.commit[0].type, C.CONFLICT);
});

test("client tags are unique among live items, and free again after delete", () => {
  const { send } = newChain();
  const a = send(commitRequest([{ idString: "a", version: 0, clientTagHash: "tag1", specifics: specifics(T.PREFERENCE) }]));
  assert.equal(a.commit[0].type, C.SUCCESS);
  const dup = send(commitRequest([{ idString: "b", version: 0, clientTagHash: "tag1", specifics: specifics(T.PREFERENCE) }]));
  assert.equal(dup.commit[0].type, C.CONFLICT);
  const del = send(commitRequest([{ idString: a.commit[0].id, version: a.commit[0].version, deleted: true, specifics: specifics(T.PREFERENCE) }]));
  assert.equal(del.commit[0].type, C.SUCCESS);
  const again = send(commitRequest([{ idString: "c", version: 0, clientTagHash: "tag1", specifics: specifics(T.PREFERENCE) }]));
  assert.equal(again.commit[0].type, C.SUCCESS);
});

test("quotas: number of items, total size, size of one item", () => {
  const { send, store } = newChain({ maxObjects: 2, maxBytes: 200, maxEntityBytes: 100 });
  const r = send(commitRequest([
    { idString: "1", version: 0, specifics: specifics(T.PREFERENCE, "a") },
    { idString: "2", version: 0, specifics: specifics(T.PREFERENCE, "b") },
    { idString: "3", version: 0, specifics: specifics(T.PREFERENCE, "c") },
  ]));
  assert.deepEqual(r.commit.map((e) => e.type), [C.SUCCESS, C.SUCCESS, C.OVER_QUOTA]);
  assert.equal(store.state().objects, 2);

  const del = send(commitRequest([{ idString: r.commit[0].id, version: r.commit[0].version, deleted: true, specifics: specifics(T.PREFERENCE) }]));
  assert.equal(del.commit[0].type, C.SUCCESS);
  assert.equal(store.state().objects, 1);

  const big = send(commitRequest([{ idString: "4", version: 0, specifics: specifics(T.PREFERENCE, "z".repeat(150)) }]));
  assert.equal(big.commit[0].type, C.OVER_QUOTA);
});

test("history is acknowledged but not stored while it is disabled", () => {
  const { send, store } = newChain();
  const r = send(commitRequest([{ idString: "h", version: 0, clientTagHash: "url1", specifics: specifics(T.HISTORY) }]));
  assert.equal(r.commit[0].type, C.SUCCESS);
  assert.equal(store.state().objects, 0);
  assert.equal(send(getUpdatesRequest([{ type: T.HISTORY }])).entries.length, 0);
});

test("history, when enabled, is keyed by its tag and expires", () => {
  const { send, store, clock } = newChain({ historyEnabled: true, historyTtlDays: 1 });
  send(commitRequest([{ idString: "h", version: 0, clientTagHash: "url1", specifics: specifics(T.HISTORY, "1") }]));
  const twice = send(commitRequest([{ idString: "h", version: 0, clientTagHash: "url1", specifics: specifics(T.HISTORY, "2") }]));
  assert.equal(twice.commit[0].type, C.SUCCESS);
  assert.equal(twice.commit[0].id, "url1");
  assert.equal(store.state().objects, 1);
  clock.t += 2 * 24 * 60 * 60 * 1000;
  assert.equal(send(getUpdatesRequest([{ type: T.HISTORY }])).entries.length, 0);
  send(commitRequest([{ idString: "p", version: 0, specifics: specifics(T.PREFERENCE) }])); // runs the daily cleanup
  assert.equal(store.state().objects, 1); // only the preference
});

test("a chain accepts a limited number of devices", () => {
  const { send } = newChain({ maxDevices: 2 });
  send(commitRequest([
    { idString: "d1", version: 0, clientTagHash: "dev1", specifics: specifics(T.DEVICE_INFO) },
    { idString: "d2", version: 0, clientTagHash: "dev2", specifics: specifics(T.DEVICE_INFO) },
  ]));
  const r = send(getUpdatesRequest([{ type: T.BOOKMARK }], { origin: NEW_CLIENT }));
  assert.equal(r.errorCode, ErrorType.THROTTLED);
});

test("wrong store birthday, and deleting the chain", () => {
  const { send } = newChain();
  const first = send(getUpdatesRequest([{ type: T.BOOKMARK }], { origin: NEW_CLIENT }));
  assert.equal(send(getUpdatesRequest([{ type: T.BOOKMARK }], { birthday: "other" })).errorCode, ErrorType.NOT_MY_BIRTHDAY);
  assert.equal(send(getUpdatesRequest([{ type: T.BOOKMARK }], { birthday: first.birthday })).errorCode, ErrorType.SUCCESS);

  assert.equal(send(clearRequest()).errorCode, ErrorType.SUCCESS);
  assert.equal(send(getUpdatesRequest([{ type: T.BOOKMARK }])).errorCode, ErrorType.DISABLED_BY_ADMIN);
});

test("registry: caps, daily limit, usage and manual closing", () => {
  const sql = memorySql();
  const day1 = Date.UTC(2027, 0, 10, 12);
  const reg = new Registry(sql, { maxChains: 3, maxNewChainsPerDay: 2, dailyRequestLimit: 1000, closeSignupsAt: 0.8 });
  assert.equal(reg.admit(day1).ok, true);
  assert.equal(reg.admit(day1).ok, true);
  assert.equal(reg.admit(day1).ok, false); // 2 per day
  const day2 = day1 + 24 * 60 * 60 * 1000;
  assert.equal(reg.admit(day2).ok, true);
  assert.equal(reg.admit(day2).ok, false); // 3 chains in total
  reg.release();
  assert.equal(reg.status(day2).signupsOpen, true);
  assert.equal(reg.status(day2).busy, false);

  reg.reportUsage(790, day2);
  assert.equal(reg.status(day2).busy, false); // 79%
  reg.reportUsage(850, day2);
  assert.equal(reg.admit(day2).ok, false); // 85% of the daily requests
  assert.equal(reg.status(day2).busy, true);
  assert.equal(reg.status(day2 + 24 * 60 * 60 * 1000).signupsOpen, true); // reopens the next day
  assert.equal(reg.status(day2 + 24 * 60 * 60 * 1000).busy, false);

  reg.setManualClosed(true);
  assert.equal(reg.status(day2 + 2 * 24 * 60 * 60 * 1000).signupsOpen, false);
  reg.setManualClosed(false);
  assert.equal(reg.status(day2 + 2 * 24 * 60 * 60 * 1000).signupsOpen, true);
});

test("a device that leaves is deleted for the others", async () => {
  const { send, store, clock } = newChain();
  const tag = await deviceInfoTagHash("cache-B");
  assert.equal(tag, "cOlzs06DlO8GJuT0JjbbamNFjRs="); // SHA-1(d2b94b00 + "DeviceInfo_cache-B")
  const first = send(getUpdatesRequest([{ type: T.DEVICE_INFO }], { origin: NEW_CLIENT }));
  send(commitRequest([
    { idString: "a", version: 0, clientTagHash: await deviceInfoTagHash("cache-A"), specifics: specifics(T.DEVICE_INFO, "PC A") },
    { idString: "b", version: 0, clientTagHash: tag, specifics: specifics(T.DEVICE_INFO, "PC B") },
  ]));
  assert.equal(store.activeDevices(), 2);
  const token = first.markers[0].token;
  const before = send(getUpdatesRequest([{ type: T.DEVICE_INFO, token }]));

  assert.equal(removeDevice(store, tag, clock.t), true);
  assert.equal(removeDevice(store, tag, clock.t), false); // already gone
  assert.equal(removeDevice(store, "unknown", clock.t), false);
  assert.equal(store.activeDevices(), 1);

  const after = send(getUpdatesRequest([{ type: T.DEVICE_INFO, token: before.markers[0].token }]));
  assert.equal(after.entries.length, 1);
  assert.equal(after.entries[0].deleted, true);
  assert.equal(after.entries[0].clientTagHash, tag);
});

// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The sync protocol for one chain: GetUpdates, Commit and ClearServerData.
// The behaviour follows Brave's go-sync (MPL-2.0, command/command.go and
// datastore/sync_entity.go), rewritten for one SQLite database per chain.
// Differences from go-sync:
//  - progress tokens and versions come from a per-chain change counter, so
//    two changes in the same millisecond can never be skipped;
//  - item counts and sizes are kept exactly in one state row;
//  - history is stored only when the server enables it (not yet).

import {
  CommitResponseType,
  DataType,
  ErrorType,
  GetUpdatesOrigin,
  decodeToken,
  emptySpecifics,
  encodeToken,
  specificsDataType,
  type ClientToServerMessage,
  type ClientToServerResponse,
  type CommitEntryResponse,
  type CommitMessage,
  type GetUpdatesMessage,
  type GetUpdatesResponse,
  type SyncEntity,
  Contents,
} from "./proto.ts";

// ---------------------------------------------------------------- storage

export type SqlValue = string | number | null | ArrayBuffer | Uint8Array;

// The subset of Durable Objects' SqlStorage that we use; the tests provide
// the same on top of node:sqlite.
export interface Sql {
  exec(query: string, ...bindings: SqlValue[]): { toArray(): Record<string, SqlValue>[] };
}

export interface Limits {
  maxDevices: number; // active devices in one chain
  maxObjects: number; // non-deleted items in one chain
  maxBytes: number; // total size of the items of one chain
  maxEntityBytes: number; // one item
  maxGetUpdatesBatch: number;
  maxCommitBatch: number;
  pollIntervalSeconds: number;
  historyEnabled: boolean;
  historyTtlDays: number;
}

export const DEFAULT_LIMITS: Limits = {
  maxDevices: 20,
  maxObjects: 50_000,
  maxBytes: 30 * 1024 * 1024,
  maxEntityBytes: 512 * 1024,
  maxGetUpdatesBatch: 500,
  maxCommitBatch: 90,
  // No push notifications (Elvind has no Google services): other devices
  // see changes at the next poll. 15 minutes keeps us inside the free plan.
  pollIntervalSeconds: 15 * 60,
  historyEnabled: false,
  historyTtlDays: 90,
};

const SCHEMA = [
  `CREATE TABLE IF NOT EXISTS state (
     id INTEGER PRIMARY KEY CHECK (id = 1),
     seq INTEGER NOT NULL,
     objects INTEGER NOT NULL,
     bytes INTEGER NOT NULL,
     birthday TEXT NOT NULL,
     disabled INTEGER NOT NULL DEFAULT 0,
     created INTEGER NOT NULL,
     last_cleanup INTEGER NOT NULL
   )`,
  `CREATE TABLE IF NOT EXISTS entities (
     id TEXT PRIMARY KEY,
     data_type INTEGER NOT NULL,
     version INTEGER NOT NULL,
     parent_id TEXT,
     mtime INTEGER NOT NULL,
     ctime INTEGER NOT NULL,
     name TEXT,
     non_unique_name TEXT,
     server_tag TEXT,
     client_tag TEXT,
     deleted INTEGER NOT NULL,
     folder INTEGER NOT NULL,
     originator_cache_guid TEXT,
     originator_client_item_id TEXT,
     specifics BLOB,
     unique_position BLOB,
     size INTEGER NOT NULL,
     expires INTEGER
   )`,
  `CREATE INDEX IF NOT EXISTS entities_by_type ON entities (data_type, version)`,
  `CREATE UNIQUE INDEX IF NOT EXISTS entities_by_client_tag
     ON entities (client_tag) WHERE client_tag IS NOT NULL AND deleted = 0 AND data_type <> ${DataType.HISTORY}`,
  `CREATE INDEX IF NOT EXISTS entities_by_server_tag ON entities (server_tag) WHERE server_tag IS NOT NULL`,
];

interface State {
  seq: number;
  objects: number;
  bytes: number;
  birthday: string;
  disabled: boolean;
  lastCleanup: number;
}

function toBytes(v: SqlValue): Uint8Array | undefined {
  if (v === null || v === undefined) return undefined;
  if (v instanceof Uint8Array) return v;
  if (v instanceof ArrayBuffer) return new Uint8Array(v);
  throw new Error("expected a blob");
}

function blob(v: Uint8Array | undefined): ArrayBuffer | null {
  if (!v) return null;
  return v.slice().buffer;
}

const str = (v: SqlValue): string | undefined => (v === null ? undefined : String(v));
const num = (v: SqlValue): number => Number(v);

export class ChainStore {
  constructor(private readonly sql: Sql) {}

  static exists(sql: Sql): boolean {
    return sql.exec(`SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = 'state'`).toArray().length > 0;
  }

  create(now: number): void {
    for (const s of SCHEMA) this.sql.exec(s);
    const birthday = crypto.randomUUID();
    this.sql.exec(
      `INSERT OR IGNORE INTO state (id, seq, objects, bytes, birthday, created, last_cleanup)
       VALUES (1, 0, 0, 0, ?, ?, ?)`,
      birthday, now, now,
    );
  }

  state(): State {
    const r = this.sql.exec(`SELECT * FROM state WHERE id = 1`).toArray()[0];
    return {
      seq: num(r.seq),
      objects: num(r.objects),
      bytes: num(r.bytes),
      birthday: String(r.birthday),
      disabled: num(r.disabled) !== 0,
      lastCleanup: num(r.last_cleanup),
    };
  }

  saveState(s: State): void {
    this.sql.exec(
      `UPDATE state SET seq = ?, objects = ?, bytes = ?, disabled = ?, last_cleanup = ? WHERE id = 1`,
      s.seq, s.objects, s.bytes, s.disabled ? 1 : 0, s.lastCleanup,
    );
  }

  get(id: string): StoredEntity | undefined {
    const r = this.sql.exec(`SELECT * FROM entities WHERE id = ?`, id).toArray()[0];
    return r ? rowToEntity(r) : undefined;
  }

  hasLiveClientTag(tag: string): boolean {
    return this.sql.exec(
      `SELECT 1 FROM entities WHERE client_tag = ? AND deleted = 0 AND data_type <> ?`,
      tag, DataType.HISTORY,
    ).toArray().length > 0;
  }

  liveByClientTag(tag: string, dataType: number): StoredEntity | undefined {
    const r = this.sql.exec(
      `SELECT * FROM entities WHERE client_tag = ? AND data_type = ? AND deleted = 0`, tag, dataType,
    ).toArray()[0];
    return r ? rowToEntity(r) : undefined;
  }

  hasServerTag(tag: string): boolean {
    return this.sql.exec(`SELECT 1 FROM entities WHERE server_tag = ?`, tag).toArray().length > 0;
  }

  activeDevices(): number {
    const r = this.sql.exec(
      `SELECT COUNT(*) AS n FROM entities WHERE data_type = ? AND deleted = 0`, DataType.DEVICE_INFO,
    ).toArray()[0];
    return num(r.n);
  }

  // Changes of one type after `afterVersion`, oldest first; one extra row
  // tells whether more remain.
  updates(dataType: number, afterVersion: number, fetchFolders: boolean, limit: number, now: number): StoredEntity[] {
    const rows = this.sql.exec(
      `SELECT * FROM entities
       WHERE data_type = ? AND version > ? ${fetchFolders ? "" : "AND folder = 0"}
         AND (expires IS NULL OR expires > ?)
       ORDER BY version LIMIT ?`,
      dataType, afterVersion, now, limit,
    ).toArray();
    return rows.map(rowToEntity);
  }

  insert(e: StoredEntity): void {
    this.sql.exec(
      `INSERT INTO entities (id, data_type, version, parent_id, mtime, ctime, name, non_unique_name,
         server_tag, client_tag, deleted, folder, originator_cache_guid, originator_client_item_id,
         specifics, unique_position, size, expires)
       VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)`,
      e.id, e.dataType, e.version, e.parentId ?? null, e.mtime, e.ctime, e.name ?? null,
      e.nonUniqueName ?? null, e.serverTag ?? null, e.clientTag ?? null, e.deleted ? 1 : 0,
      e.folder ? 1 : 0, e.originatorCacheGuid ?? null, e.originatorClientItemId ?? null,
      blob(e.specifics), blob(e.uniquePosition), e.size, e.expires ?? null,
    );
  }

  update(e: StoredEntity): void {
    this.sql.exec(
      `UPDATE entities SET version = ?, parent_id = ?, mtime = ?, name = ?, non_unique_name = ?,
         deleted = ?, folder = ?, specifics = ?, unique_position = ?, size = ?, expires = ?
       WHERE id = ?`,
      e.version, e.parentId ?? null, e.mtime, e.name ?? null, e.nonUniqueName ?? null,
      e.deleted ? 1 : 0, e.folder ? 1 : 0, blob(e.specifics), blob(e.uniquePosition), e.size,
      e.expires ?? null, e.id,
    );
  }

  // Removes expired history items; returns how many live items and bytes went.
  deleteExpired(now: number): { objects: number; bytes: number } {
    const r = this.sql.exec(
      `SELECT COUNT(*) AS n, COALESCE(SUM(size), 0) AS b,
              COALESCE(SUM(CASE WHEN deleted = 0 THEN 1 ELSE 0 END), 0) AS live
       FROM entities WHERE expires IS NOT NULL AND expires <= ?`, now,
    ).toArray()[0];
    if (num(r.n) === 0) return { objects: 0, bytes: 0 };
    this.sql.exec(`DELETE FROM entities WHERE expires IS NOT NULL AND expires <= ?`, now);
    return { objects: num(r.live), bytes: num(r.b) };
  }

  clearAll(): void {
    this.sql.exec(`DELETE FROM entities`);
  }
}

export interface StoredEntity {
  id: string;
  dataType: number;
  version: number;
  parentId?: string;
  mtime: number;
  ctime: number;
  name?: string;
  nonUniqueName?: string;
  serverTag?: string;
  clientTag?: string;
  deleted: boolean;
  folder: boolean;
  originatorCacheGuid?: string;
  originatorClientItemId?: string;
  specifics?: Uint8Array;
  uniquePosition?: Uint8Array;
  size: number;
  expires?: number;
}

function rowToEntity(r: Record<string, SqlValue>): StoredEntity {
  return {
    id: String(r.id),
    dataType: num(r.data_type),
    version: num(r.version),
    parentId: str(r.parent_id),
    mtime: num(r.mtime),
    ctime: num(r.ctime),
    name: str(r.name),
    nonUniqueName: str(r.non_unique_name),
    serverTag: str(r.server_tag),
    clientTag: str(r.client_tag),
    deleted: num(r.deleted) !== 0,
    folder: num(r.folder) !== 0,
    originatorCacheGuid: str(r.originator_cache_guid),
    originatorClientItemId: str(r.originator_client_item_id),
    specifics: toBytes(r.specifics),
    uniquePosition: toBytes(r.unique_position),
    size: num(r.size),
    expires: r.expires === null ? undefined : num(r.expires),
  };
}

function toProto(e: StoredEntity): SyncEntity {
  return {
    idString: e.id,
    parentIdString: e.parentId,
    version: e.version,
    mtime: e.mtime,
    ctime: e.ctime,
    name: e.name,
    nonUniqueName: e.nonUniqueName,
    serverDefinedUniqueTag: e.serverTag,
    clientTagHash: e.clientTag,
    originatorCacheGuid: e.originatorCacheGuid,
    originatorClientItemId: e.originatorClientItemId,
    deleted: e.deleted,
    folder: e.folder,
    specifics: e.specifics,
    uniquePosition: e.uniquePosition,
  };
}

// ---------------------------------------------------------------- handler

const DAY_MS = 24 * 60 * 60 * 1000;

// Permanent folders that Chromium expects the server to create, as Google's
// server and go-sync do (command/server_defined_unique_entity.go).
const NIGORI_TAG = "google_chrome_nigori";
const BOOKMARKS_TAG = "google_chrome_bookmarks";
const BOOKMARK_SUBFOLDERS: [string, string][] = [
  ["Bookmark Bar", "bookmark_bar"],
  ["Other Bookmarks", "other_bookmarks"],
  ["Synced Bookmarks", "synced_bookmarks"],
];

export class ChainHandler {
  private st: State;

  constructor(
    private readonly store: ChainStore,
    private readonly limits: Limits = DEFAULT_LIMITS,
    private readonly now: () => number = Date.now,
  ) {
    this.st = store.state();
  }

  handle(msg: ClientToServerMessage): ClientToServerResponse {
    const rsp: ClientToServerResponse = {
      errorCode: ErrorType.SUCCESS,
      storeBirthday: this.st.birthday,
      pollIntervalSeconds: this.limits.pollIntervalSeconds,
      maxCommitBatchSize: this.limits.maxCommitBatch,
    };
    if (this.st.disabled) {
      // The chain was deleted from a device: every device must leave it.
      return { errorCode: ErrorType.DISABLED_BY_ADMIN, errorMessage: "This sync chain was deleted." };
    }
    if (msg.storeBirthday && msg.storeBirthday !== this.st.birthday) {
      return { ...rsp, errorCode: ErrorType.NOT_MY_BIRTHDAY };
    }

    switch (msg.contents) {
      case Contents.GET_UPDATES:
        return this.getUpdates(msg.getUpdates, rsp);
      case Contents.COMMIT:
        return this.commit(msg.commit, rsp);
      case Contents.CLEAR_SERVER_DATA:
        this.store.clearAll();
        this.st = { ...this.st, objects: 0, bytes: 0, disabled: true };
        this.store.saveState(this.st);
        return { ...rsp, clearServerData: true };
      default:
        return { ...rsp, errorCode: ErrorType.TRANSIENT_ERROR, errorMessage: "unsupported message" };
    }
  }

  get chainDeleted(): boolean {
    return this.st.disabled;
  }

  private getUpdates(gu: GetUpdatesMessage | undefined, rsp: ClientToServerResponse): ClientToServerResponse {
    const now = this.now();
    const result: GetUpdatesResponse = { entries: [], changesRemaining: 0, newProgressMarker: [], encryptionKeys: [] };
    rsp.getUpdates = result;
    if (!gu) return rsp;

    const isNewClient = gu.origin === GetUpdatesOrigin.NEW_CLIENT;
    if (isNewClient) {
      if (this.store.activeDevices() >= this.limits.maxDevices) {
        return { ...rsp, getUpdates: undefined, errorCode: ErrorType.THROTTLED,
          errorMessage: "Too many devices in this sync chain." };
      }
      this.ensurePermanentEntities(now);
    }

    const max = this.limits.maxGetUpdatesBatch;
    for (const marker of gu.fromProgressMarker) {
      const dataType = marker.dataTypeId ?? 0;
      const after = decodeToken(marker.token);
      const out = { dataTypeId: dataType, token: encodeToken(after) };
      result.newProgressMarker.push(out);

      if (dataType === DataType.NIGORI && isNewClient) {
        // As go-sync: the client brings its own keys (custom passphrase from
        // the 24-word code), but Chromium wants a keystore key to start.
        result.encryptionKeys = [new TextEncoder().encode("1234")];
      }

      const room = max - result.entries.length;
      if (room <= 0) {
        result.changesRemaining = 1;
        continue;
      }
      const rows = this.store.updates(dataType, after, gu.fetchFolders, room + 1, now);
      if (rows.length > room) {
        result.changesRemaining = 1; // Chromium only checks for non-zero.
        rows.length = room;
      }
      for (const r of rows) result.entries.push(toProto(r));
      if (rows.length > 0) out.token = encodeToken(rows[rows.length - 1].version);
    }
    return rsp;
  }

  private ensurePermanentEntities(now: number): void {
    if (this.store.hasServerTag(NIGORI_TAG)) return;
    const make = (name: string, tag: string, parent: string, dataType: number): StoredEntity => {
      const specifics = emptySpecifics(dataType);
      return {
        id: crypto.randomUUID(), dataType, version: ++this.st.seq, parentId: parent,
        mtime: now, ctime: now, name, serverTag: tag, deleted: false, folder: true,
        specifics, size: specifics.length + name.length,
      };
    };
    this.store.insert(make("Nigori", NIGORI_TAG, "0", DataType.NIGORI));
    const root = make("Bookmarks", BOOKMARKS_TAG, "0", DataType.BOOKMARK);
    this.store.insert(root);
    for (const [name, tag] of BOOKMARK_SUBFOLDERS) {
      this.store.insert(make(name, tag, root.id, DataType.BOOKMARK));
    }
    this.store.saveState(this.st);
  }

  private commit(commit: CommitMessage | undefined, rsp: ClientToServerResponse): ClientToServerResponse {
    const now = this.now();
    const entries: CommitEntryResponse[] = [];
    rsp.commit = entries;
    if (!commit) return rsp;

    if (now - this.st.lastCleanup > DAY_MS) {
      const gone = this.store.deleteExpired(now);
      this.st.objects -= gone.objects;
      this.st.bytes -= gone.bytes;
      this.st.lastCleanup = now;
    }

    const idMap = new Map<string, string>();
    for (const e of commit.entries.slice(0, this.limits.maxCommitBatch)) {
      entries.push(this.commitEntry(e, commit.cacheGuid, idMap, now));
    }
    for (let i = this.limits.maxCommitBatch; i < commit.entries.length; i++) {
      entries.push({ responseType: CommitResponseType.TRANSIENT_ERROR, errorMessage: "commit batch too large" });
    }
    this.store.saveState(this.st);
    return rsp;
  }

  private commitEntry(
    e: SyncEntity, cacheGuid: string | undefined, idMap: Map<string, string>, now: number,
  ): CommitEntryResponse {
    const invalid = (m: string) => ({ responseType: CommitResponseType.INVALID_MESSAGE, errorMessage: m });
    if (e.idString === undefined) return invalid("missing id_string");
    if (e.version === undefined) return invalid("missing version");
    if (!e.specifics) return invalid("missing specifics");
    const dataType = specificsDataType(e.specifics);
    if (dataType === undefined) return invalid("empty specifics");

    const size = e.specifics.length + (e.uniquePosition?.length ?? 0) +
      (e.name?.length ?? 0) + (e.nonUniqueName?.length ?? 0);
    if (size > this.limits.maxEntityBytes) {
      return { responseType: CommitResponseType.OVER_QUOTA, errorMessage: "item too large" };
    }

    const isHistory = dataType === DataType.HISTORY || dataType === DataType.HISTORY_DELETE_DIRECTIVE;
    if (isHistory && !this.limits.historyEnabled) {
      // History sync is not offered yet. Acknowledge without storing, as
      // go-sync does above its history quota, so other types keep syncing.
      return { responseType: CommitResponseType.SUCCESS, idString: e.idString, version: e.version || 1 };
    }

    let id = e.idString;
    let originatorCacheGuid: string | undefined;
    let originatorClientItemId: string | undefined;
    if (cacheGuid !== undefined) {
      if (e.version === 0) id = crypto.randomUUID();
      originatorCacheGuid = cacheGuid;
      originatorClientItemId = e.idString;
    }
    if (dataType === DataType.HISTORY) {
      if (!e.clientTagHash) return invalid("history item without client tag");
      id = e.clientTagHash;
    }
    let parentId = e.parentIdString;
    if (parentId !== undefined && idMap.has(parentId)) parentId = idMap.get(parentId);

    const expires = isHistory ? now + this.limits.historyTtlDays * DAY_MS : undefined;
    const existing = dataType === DataType.HISTORY || e.version !== 0 ? this.store.get(id) : undefined;
    const isUpdate = dataType === DataType.HISTORY ? existing !== undefined : e.version !== 0;
    const version = this.st.seq + 1;

    if (!isUpdate) {
      const deleted = e.deleted ?? false;
      if (!deleted && this.st.objects >= this.limits.maxObjects) {
        return { responseType: CommitResponseType.OVER_QUOTA,
          errorMessage: `There are already ${this.st.objects} non-deleted objects in store` };
      }
      if (this.st.bytes + size > this.limits.maxBytes) {
        return { responseType: CommitResponseType.OVER_QUOTA, errorMessage: "sync chain storage is full" };
      }
      if (e.clientTagHash && dataType !== DataType.HISTORY && this.store.hasLiveClientTag(e.clientTagHash)) {
        return { responseType: CommitResponseType.CONFLICT };
      }
      if (cacheGuid === undefined && this.store.get(id)) return { responseType: CommitResponseType.CONFLICT };
      this.store.insert({
        id, dataType, version, parentId, mtime: now, ctime: e.ctime ?? now,
        name: e.name, nonUniqueName: e.nonUniqueName, serverTag: e.serverDefinedUniqueTag,
        clientTag: e.clientTagHash, deleted, folder: e.folder ?? false,
        originatorCacheGuid, originatorClientItemId, specifics: e.specifics,
        uniquePosition: e.uniquePosition, size, expires,
      });
      this.st.seq = version;
      if (!deleted) this.st.objects++;
      this.st.bytes += size;
      if (originatorClientItemId !== undefined) idMap.set(originatorClientItemId, id);
      return { responseType: CommitResponseType.SUCCESS, idString: id, version };
    }

    if (!existing) return { responseType: CommitResponseType.CONFLICT };
    if (dataType !== DataType.HISTORY && existing.version !== e.version) {
      return { responseType: CommitResponseType.CONFLICT };
    }
    if (size > existing.size && this.st.bytes + size - existing.size > this.limits.maxBytes) {
      return { responseType: CommitResponseType.OVER_QUOTA, errorMessage: "sync chain storage is full" };
    }
    const deleted = e.deleted ?? existing.deleted;
    if (existing.deleted && !deleted && existing.clientTag && dataType !== DataType.HISTORY &&
        this.store.hasLiveClientTag(existing.clientTag)) {
      return { responseType: CommitResponseType.CONFLICT };
    }
    this.store.update({
      ...existing,
      version,
      mtime: now,
      parentId: parentId ?? existing.parentId,
      name: e.name ?? existing.name,
      nonUniqueName: e.nonUniqueName ?? existing.nonUniqueName,
      deleted,
      folder: e.folder ?? existing.folder,
      specifics: e.specifics,
      uniquePosition: e.uniquePosition ?? existing.uniquePosition,
      size,
      expires: expires ?? existing.expires,
    });
    this.st.seq = version;
    if (!existing.deleted && deleted) this.st.objects--;
    if (existing.deleted && !deleted) this.st.objects++;
    this.st.bytes += size - existing.size;
    return { responseType: CommitResponseType.SUCCESS, idString: id, version };
  }
}

// The entry point used by the Durable Object.
export function handleMessage(
  store: ChainStore, msg: ClientToServerMessage, limits: Limits, now: () => number = Date.now,
): { response: ClientToServerResponse; chainDeleted: boolean } {
  const h = new ChainHandler(store, limits, now);
  const response = h.handle(msg);
  return { response, chainDeleted: h.chainDeleted };
}

// ------------------------------------------------------- leaving a chain

// An EntitySpecifics holding only an empty device_info field.
function emptyDeviceInfoSpecifics(): Uint8Array {
  const bytes: number[] = [];
  let key = DataType.DEVICE_INFO * 8 + 2; // field number, length-delimited
  while (key >= 0x80) {
    bytes.push((key & 0x7f) | 0x80);
    key = Math.floor(key / 128);
  }
  bytes.push(key, 0);
  return new Uint8Array(bytes);
}

// The client tag hash Chromium gives a device's DEVICE_INFO entity
// (ClientTagHash::FromUnhashed, DeviceInfoUtil::SpecificsToTag): base64 of
// SHA-1 over an empty device_info EntitySpecifics + "DeviceInfo_" + cache GUID.
export async function deviceInfoTagHash(cacheGuid: string): Promise<string> {
  const prefix = emptyDeviceInfoSpecifics();
  const tag = new TextEncoder().encode("DeviceInfo_" + cacheGuid);
  const input = new Uint8Array(prefix.length + tag.length);
  input.set(prefix);
  input.set(tag, prefix.length);
  const digest = new Uint8Array(await crypto.subtle.digest("SHA-1", input));
  return btoa(String.fromCharCode(...digest));
}

// A device that leaves the chain asks the server to delete its DEVICE_INFO,
// so it disappears from the other devices' lists at their next sync instead
// of after 14 days. The tombstone keeps no device name.
export function removeDevice(store: ChainStore, tagHash: string, now: number): boolean {
  const st = store.state();
  if (st.disabled) return false;
  const e = store.liveByClientTag(tagHash, DataType.DEVICE_INFO);
  if (!e) return false;
  const specifics = emptyDeviceInfoSpecifics();
  st.seq++;
  store.update({ ...e, version: st.seq, mtime: now, deleted: true, specifics, size: specifics.length });
  st.objects--;
  st.bytes += specifics.length - e.size;
  store.saveState(st);
  return true;
}

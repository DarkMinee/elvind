// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// A small hand-written codec for the part of Chromium's sync protocol
// (components/sync/protocol/sync.proto, Chromium 158) that the server uses.
// Entity specifics and unique positions stay opaque bytes: the server never
// needs to understand them, and most of them are encrypted anyway.

// ---------------------------------------------------------------- reader

export class Reader {
  pos = 0;
  constructor(private readonly buf: Uint8Array) {}

  get done(): boolean {
    return this.pos >= this.buf.length;
  }

  varint(): bigint {
    let result = 0n;
    let shift = 0n;
    for (;;) {
      if (this.pos >= this.buf.length) throw new Error("truncated varint");
      const b = this.buf[this.pos++];
      result |= BigInt(b & 0x7f) << shift;
      if ((b & 0x80) === 0) return result;
      shift += 7n;
      if (shift > 63n) throw new Error("varint too long");
    }
  }

  int(): number {
    return Number(BigInt.asIntN(64, this.varint()));
  }

  bytes(): Uint8Array {
    const len = Number(this.varint());
    if (this.pos + len > this.buf.length) throw new Error("truncated bytes");
    const out = this.buf.subarray(this.pos, this.pos + len);
    this.pos += len;
    return out;
  }

  string(): string {
    return new TextDecoder().decode(this.bytes());
  }

  tag(): { field: number; wire: number } {
    const t = Number(this.varint());
    return { field: t >>> 3, wire: t & 7 };
  }

  skip(wire: number, field: number): void {
    switch (wire) {
      case 0:
        this.varint();
        return;
      case 1:
        this.pos += 8;
        return;
      case 2:
        this.bytes();
        return;
      case 3: {
        // Group: skip until the matching end tag.
        for (;;) {
          const t = this.tag();
          if (t.wire === 4) {
            if (t.field !== field) throw new Error("mismatched group end");
            return;
          }
          this.skip(t.wire, t.field);
        }
      }
      case 5:
        this.pos += 4;
        return;
      default:
        throw new Error(`unsupported wire type ${wire}`);
    }
  }
}

// ---------------------------------------------------------------- writer

export class Writer {
  private chunks: number[] = [];

  varint(v: bigint | number): this {
    let n = BigInt.asUintN(64, BigInt(v));
    while (n > 0x7fn) {
      this.chunks.push(Number(n & 0x7fn) | 0x80);
      n >>= 7n;
    }
    this.chunks.push(Number(n));
    return this;
  }

  tag(field: number, wire: number): this {
    return this.varint((field << 3) | wire);
  }

  int(field: number, v: number | undefined): this {
    if (v === undefined) return this;
    return this.tag(field, 0).varint(v);
  }

  bool(field: number, v: boolean | undefined): this {
    if (v === undefined) return this;
    return this.tag(field, 0).varint(v ? 1 : 0);
  }

  bytes(field: number, v: Uint8Array | undefined): this {
    if (v === undefined) return this;
    this.tag(field, 2).varint(v.length);
    for (const b of v) this.chunks.push(b);
    return this;
  }

  string(field: number, v: string | undefined): this {
    if (v === undefined) return this;
    return this.bytes(field, new TextEncoder().encode(v));
  }

  message(field: number, w: Writer | undefined): this {
    if (w === undefined) return this;
    return this.bytes(field, w.finish());
  }

  groupStart(field: number): this {
    return this.tag(field, 3);
  }

  groupEnd(field: number): this {
    return this.tag(field, 4);
  }

  finish(): Uint8Array {
    return Uint8Array.from(this.chunks);
  }
}

// ---------------------------------------------------------------- enums

export const Contents = {
  COMMIT: 1,
  GET_UPDATES: 2,
  CLEAR_SERVER_DATA: 5,
} as const;

export const ErrorType = {
  SUCCESS: 0,
  NOT_MY_BIRTHDAY: 2,
  THROTTLED: 3,
  TRANSIENT_ERROR: 8,
  DISABLED_BY_ADMIN: 10,
} as const;

export const GetUpdatesOrigin = {
  PERIODIC: 4,
  NEW_CLIENT: 9,
} as const;

export const CommitResponseType = {
  SUCCESS: 1,
  CONFLICT: 2,
  INVALID_MESSAGE: 4,
  OVER_QUOTA: 5,
  TRANSIENT_ERROR: 6,
} as const;

// Field numbers of EntitySpecifics = data type ids.
export const DataType = {
  BOOKMARK: 32904,
  NIGORI: 47745,
  DEVICE_INFO: 154522,
  HISTORY_DELETE_DIRECTIVE: 150251,
  HISTORY: 963985,
} as const;

// ---------------------------------------------------------------- messages

export interface SyncEntity {
  idString?: string; // 1
  parentIdString?: string; // 2
  version?: number; // 4
  mtime?: number; // 5
  ctime?: number; // 6
  name?: string; // 7
  nonUniqueName?: string; // 8
  serverDefinedUniqueTag?: string; // 10
  deleted?: boolean; // 18
  originatorCacheGuid?: string; // 19
  originatorClientItemId?: string; // 20
  specifics?: Uint8Array; // 21, EntitySpecifics kept as bytes
  folder?: boolean; // 22
  clientTagHash?: string; // 23
  uniquePosition?: Uint8Array; // 25, kept as bytes
}

export interface ProgressMarker {
  dataTypeId?: number; // 1
  token?: Uint8Array; // 2
}

export interface GetUpdatesMessage {
  fetchFolders: boolean; // 3, default true
  fromProgressMarker: ProgressMarker[]; // 6
  needEncryptionKey: boolean; // 8
  origin?: number; // 9
}

export interface CommitMessage {
  entries: SyncEntity[]; // 1
  cacheGuid?: string; // 2
}

export interface ClientToServerMessage {
  share?: string; // 1
  contents?: number; // 3
  commit?: CommitMessage; // 4
  getUpdates?: GetUpdatesMessage; // 5
  storeBirthday?: string; // 7
  clearServerData: boolean; // 15 present
}

export function decodeSyncEntity(buf: Uint8Array): SyncEntity {
  const r = new Reader(buf);
  const e: SyncEntity = {};
  while (!r.done) {
    const { field, wire } = r.tag();
    switch (field) {
      case 1: e.idString = r.string(); break;
      case 2: e.parentIdString = r.string(); break;
      case 4: e.version = r.int(); break;
      case 5: e.mtime = r.int(); break;
      case 6: e.ctime = r.int(); break;
      case 7: e.name = r.string(); break;
      case 8: e.nonUniqueName = r.string(); break;
      case 10: e.serverDefinedUniqueTag = r.string(); break;
      case 18: e.deleted = r.int() !== 0; break;
      case 19: e.originatorCacheGuid = r.string(); break;
      case 20: e.originatorClientItemId = r.string(); break;
      case 21: e.specifics = r.bytes().slice(); break;
      case 22: e.folder = r.int() !== 0; break;
      case 23: e.clientTagHash = r.string(); break;
      case 25: e.uniquePosition = r.bytes().slice(); break;
      default: r.skip(wire, field);
    }
  }
  return e;
}

export function encodeSyncEntity(e: SyncEntity): Writer {
  return new Writer()
    .string(1, e.idString)
    .string(2, e.parentIdString)
    .int(4, e.version)
    .int(5, e.mtime)
    .int(6, e.ctime)
    .string(7, e.name)
    .string(8, e.nonUniqueName)
    .string(10, e.serverDefinedUniqueTag)
    .bool(18, e.deleted)
    .string(19, e.originatorCacheGuid)
    .string(20, e.originatorClientItemId)
    .bytes(21, e.specifics)
    .bool(22, e.folder)
    .string(23, e.clientTagHash)
    .bytes(25, e.uniquePosition);
}

function decodeProgressMarker(buf: Uint8Array): ProgressMarker {
  const r = new Reader(buf);
  const m: ProgressMarker = {};
  while (!r.done) {
    const { field, wire } = r.tag();
    if (field === 1 && wire === 0) m.dataTypeId = r.int();
    else if (field === 2 && wire === 2) m.token = r.bytes().slice();
    else r.skip(wire, field);
  }
  return m;
}

function decodeGetUpdates(buf: Uint8Array): GetUpdatesMessage {
  const r = new Reader(buf);
  const m: GetUpdatesMessage = { fetchFolders: true, fromProgressMarker: [], needEncryptionKey: false };
  while (!r.done) {
    const { field, wire } = r.tag();
    if (field === 3 && wire === 0) m.fetchFolders = r.int() !== 0;
    else if (field === 6 && wire === 2) m.fromProgressMarker.push(decodeProgressMarker(r.bytes()));
    else if (field === 8 && wire === 0) m.needEncryptionKey = r.int() !== 0;
    else if (field === 9 && wire === 0) m.origin = r.int();
    else r.skip(wire, field);
  }
  return m;
}

function decodeCommit(buf: Uint8Array): CommitMessage {
  const r = new Reader(buf);
  const m: CommitMessage = { entries: [] };
  while (!r.done) {
    const { field, wire } = r.tag();
    if (field === 1 && wire === 2) m.entries.push(decodeSyncEntity(r.bytes()));
    else if (field === 2 && wire === 2) m.cacheGuid = r.string();
    else r.skip(wire, field);
  }
  return m;
}

export function decodeClientToServerMessage(buf: Uint8Array): ClientToServerMessage {
  const r = new Reader(buf);
  const m: ClientToServerMessage = { clearServerData: false };
  while (!r.done) {
    const { field, wire } = r.tag();
    if (field === 1 && wire === 2) m.share = r.string();
    else if (field === 3 && wire === 0) m.contents = r.int();
    else if (field === 4 && wire === 2) m.commit = decodeCommit(r.bytes());
    else if (field === 5 && wire === 2) m.getUpdates = decodeGetUpdates(r.bytes());
    else if (field === 7 && wire === 2) m.storeBirthday = r.string();
    else if (field === 15 && wire === 2) { r.bytes(); m.clearServerData = true; }
    else r.skip(wire, field);
  }
  return m;
}

// The data type of an EntitySpecifics is the number of its one set field,
// other than field 1 (`encrypted`, which sits beside the type's own field).
export function specificsDataType(specifics: Uint8Array): number | undefined {
  const r = new Reader(specifics);
  while (!r.done) {
    const { field, wire } = r.tag();
    if (field !== 1) return field;
    r.skip(wire, field);
  }
  return undefined;
}

// An EntitySpecifics with only the (empty) field of the given type.
export function emptySpecifics(dataType: number): Uint8Array {
  return new Writer().bytes(dataType, new Uint8Array(0)).finish();
}

// ---------------------------------------------------------------- responses

export interface CommitEntryResponse {
  responseType: number; // 2
  idString?: string; // 3
  version?: number; // 6
  errorMessage?: string; // 9
}

export interface GetUpdatesResponse {
  entries: SyncEntity[]; // 1
  changesRemaining: number; // 4
  newProgressMarker: ProgressMarker[]; // 5
  encryptionKeys: Uint8Array[]; // 6
}

export interface ClientToServerResponse {
  commit?: CommitEntryResponse[]; // 1
  getUpdates?: GetUpdatesResponse; // 2
  errorCode: number; // 4
  errorMessage?: string; // 5
  storeBirthday?: string; // 6
  pollIntervalSeconds?: number; // 7.1
  maxCommitBatchSize?: number; // 7.3
  throttleDelaySeconds?: number; // 7.5
  clearServerData?: boolean; // 15
}

export function encodeClientToServerResponse(m: ClientToServerResponse): Uint8Array {
  const w = new Writer();
  if (m.commit) {
    const c = new Writer();
    for (const e of m.commit) {
      // EntryResponse is a proto2 group, field 1.
      c.groupStart(1)
        .int(2, e.responseType)
        .string(3, e.idString)
        .int(6, e.version)
        .string(9, e.errorMessage)
        .groupEnd(1);
    }
    w.message(1, c);
  }
  if (m.getUpdates) {
    const g = new Writer();
    for (const e of m.getUpdates.entries) g.message(1, encodeSyncEntity(e));
    g.int(4, m.getUpdates.changesRemaining);
    for (const p of m.getUpdates.newProgressMarker) {
      g.message(5, new Writer().int(1, p.dataTypeId).bytes(2, p.token));
    }
    for (const k of m.getUpdates.encryptionKeys) g.bytes(6, k);
    w.message(2, g);
  }
  w.int(4, m.errorCode);
  w.string(5, m.errorMessage);
  w.string(6, m.storeBirthday);
  if (m.pollIntervalSeconds !== undefined || m.maxCommitBatchSize !== undefined ||
      m.throttleDelaySeconds !== undefined) {
    w.message(7, new Writer()
      .int(1, m.pollIntervalSeconds)
      .int(3, m.maxCommitBatchSize)
      .int(5, m.throttleDelaySeconds));
  }
  if (m.clearServerData) w.message(15, new Writer());
  return w.finish();
}

// Progress tokens are our own: the chain's change counter as a varint.
export function encodeToken(seq: number): Uint8Array {
  return new Writer().varint(seq).finish();
}

export function decodeToken(token: Uint8Array | undefined): number {
  if (!token || token.length === 0) return 0;
  try {
    const n = new Reader(token).int();
    return n > 0 ? n : 0;
  } catch {
    return 0;
  }
}

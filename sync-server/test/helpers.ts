// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Test helpers: SQLite through node:sqlite with the Durable Objects API shape,
// and a tiny sync client that encodes requests and decodes responses the way
// Chromium does.

import { DatabaseSync } from "node:sqlite";
import { Reader, Writer, decodeSyncEntity, encodeSyncEntity, type SyncEntity } from "../src/proto.ts";
import type { Sql, SqlValue } from "../src/sync.ts";

export function memorySql(): Sql {
  const db = new DatabaseSync(":memory:");
  return {
    exec(query: string, ...bindings: SqlValue[]) {
      const args = bindings.map((b) => (b instanceof ArrayBuffer ? new Uint8Array(b) : b));
      const stmt = db.prepare(query);
      const isRead = /^\s*(SELECT|WITH)/i.test(query);
      const rows = isRead ? (stmt.all(...(args as never[])) as Record<string, SqlValue>[]) : (stmt.run(...(args as never[])), []);
      return { toArray: () => rows };
    },
  };
}

export const T = { BOOKMARK: 32904, NIGORI: 47745, DEVICE_INFO: 154522, HISTORY: 963985, PREFERENCE: 37702 };

export function specifics(dataType: number, payload = "x", encrypted = false): Uint8Array {
  const w = new Writer();
  if (encrypted) w.message(1, new Writer().string(1, "key").string(2, payload));
  w.bytes(dataType, encrypted ? new Uint8Array(0) : new TextEncoder().encode(payload));
  return w.finish();
}

export function getUpdatesRequest(markers: { type: number; token?: Uint8Array }[], opts: {
  origin?: number; birthday?: string; fetchFolders?: boolean } = {}): Uint8Array {
  const gu = new Writer();
  if (opts.fetchFolders === false) gu.bool(3, false);
  for (const m of markers) gu.message(6, new Writer().int(1, m.type).bytes(2, m.token));
  gu.int(9, opts.origin ?? 1);
  return new Writer().string(1, "share").int(3, 2).message(5, gu).string(7, opts.birthday).finish();
}

export function commitRequest(entries: SyncEntity[], cacheGuid = "cache-A", birthday?: string): Uint8Array {
  const c = new Writer();
  for (const e of entries) c.message(1, encodeSyncEntity(e));
  c.string(2, cacheGuid);
  return new Writer().string(1, "share").int(3, 1).message(4, c).string(7, birthday).finish();
}

export function clearRequest(): Uint8Array {
  return new Writer().string(1, "share").int(3, 5).message(15, new Writer()).finish();
}

export interface DecodedResponse {
  errorCode: number;
  errorMessage?: string;
  birthday?: string;
  pollInterval?: number;
  throttleDelay?: number;
  entries: SyncEntity[];
  changesRemaining?: number;
  markers: { type: number; token: Uint8Array }[];
  encryptionKeys: Uint8Array[];
  commit: { type: number; id?: string; version?: number; error?: string }[];
}

export function decodeResponse(buf: Uint8Array): DecodedResponse {
  const out: DecodedResponse = { errorCode: 100, entries: [], markers: [], encryptionKeys: [], commit: [] };
  const r = new Reader(buf);
  while (!r.done) {
    const { field, wire } = r.tag();
    if (field === 1) {
      const c = new Reader(r.bytes());
      while (!c.done) {
        const t = c.tag();
        if (t.field !== 1 || t.wire !== 3) throw new Error("EntryResponse must be a group");
        const e: DecodedResponse["commit"][number] = { type: 0 };
        for (;;) {
          const f = c.tag();
          if (f.wire === 4) break;
          if (f.field === 2) e.type = c.int();
          else if (f.field === 3) e.id = c.string();
          else if (f.field === 6) e.version = c.int();
          else if (f.field === 9) e.error = c.string();
          else c.skip(f.wire, f.field);
        }
        out.commit.push(e);
      }
    } else if (field === 2) {
      const g = new Reader(r.bytes());
      while (!g.done) {
        const t = g.tag();
        if (t.field === 1) out.entries.push(decodeSyncEntity(g.bytes()));
        else if (t.field === 4) out.changesRemaining = g.int();
        else if (t.field === 5) {
          const m = new Reader(g.bytes());
          const marker = { type: 0, token: new Uint8Array(0) };
          while (!m.done) {
            const f = m.tag();
            if (f.field === 1) marker.type = m.int();
            else if (f.field === 2) marker.token = m.bytes().slice();
            else m.skip(f.wire, f.field);
          }
          out.markers.push(marker);
        } else if (t.field === 6) out.encryptionKeys.push(g.bytes().slice());
        else g.skip(t.wire, t.field);
      }
    } else if (field === 4) out.errorCode = r.int();
    else if (field === 5) out.errorMessage = r.string();
    else if (field === 6) out.birthday = r.string();
    else if (field === 7) {
      const c = new Reader(r.bytes());
      while (!c.done) {
        const t = c.tag();
        if (t.field === 1) out.pollInterval = c.int();
        else if (t.field === 5) out.throttleDelay = c.int();
        else c.skip(t.wire, t.field);
      }
    } else r.skip(wire, field);
  }
  return out;
}

// Signs an access token as the browser will (same format as Brave).
export async function makeToken(timestamp = Date.now()): Promise<{ header: string; publicKeyHex: string }> {
  const pair = (await crypto.subtle.generateKey({ name: "Ed25519" }, true, ["sign", "verify"])) as CryptoKeyPair;
  const pub = new Uint8Array(await crypto.subtle.exportKey("raw", pair.publicKey));
  const ts = new TextEncoder().encode(String(timestamp));
  const sig = new Uint8Array(await crypto.subtle.sign({ name: "Ed25519" }, pair.privateKey, ts));
  const hex = (b: Uint8Array) => Array.from(b, (x) => x.toString(16).padStart(2, "0")).join("");
  const raw = `${hex(ts)}|${hex(sig)}|${hex(pub)}`;
  const b64 = btoa(raw).replace(/\+/g, "-").replace(/\//g, "_");
  return { header: `Bearer ${b64}`, publicKeyHex: hex(pub) };
}

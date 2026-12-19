// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// End-to-end check against a running server (npx wrangler dev, with
// .dev.vars holding ADMIN_TOKEN=test-admin and MAX_NEW_CHAINS_PER_DAY=2):
//   node --experimental-transform-types test/e2e.ts http://127.0.0.1:8787

import assert from "node:assert/strict";
import { CommitResponseType as C, ErrorType } from "../src/proto.ts";
import { T, clearRequest, commitRequest, decodeResponse, getUpdatesRequest, makeToken, specifics } from "./helpers.ts";

const base = process.argv[2] ?? "http://127.0.0.1:8787";

async function post(header: string, body: Uint8Array, gzip = false) {
  let payload: BodyInit = body;
  const headers: Record<string, string> = { authorization: header, "content-type": "application/octet-stream" };
  if (gzip) {
    payload = await new Response(new Blob([body]).stream().pipeThrough(new CompressionStream("gzip"))).arrayBuffer();
    headers["content-encoding"] = "gzip";
  }
  const res = await fetch(`${base}/v2/command/`, { method: "POST", headers, body: payload });
  assert.equal(res.status, 200, await res.clone().text());
  return decodeResponse(new Uint8Array(await res.arrayBuffer()));
}

const chain = await makeToken();

// Device A joins and adds a bookmark.
const a = await post(chain.header, getUpdatesRequest([{ type: T.NIGORI }, { type: T.BOOKMARK }], { origin: 9 }));
assert.equal(a.errorCode, ErrorType.SUCCESS);
assert.equal(a.entries.length, 5);
const bar = a.entries.find((e) => e.serverDefinedUniqueTag === "bookmark_bar")!;
const c = await post(chain.header, commitRequest(
  [{ idString: "x", parentIdString: bar.idString, version: 0, specifics: specifics(T.BOOKMARK, "secret", true) }],
  "device-A", a.birthday), true);
assert.equal(c.commit[0].type, C.SUCCESS);

// Device B (same 24 words, so same key) sees it.
const b = await post(chain.header, getUpdatesRequest([{ type: T.BOOKMARK }], { origin: 9 }));
assert.ok(b.entries.some((e) => e.idString === c.commit[0].id && e.parentIdString === bar.idString));
console.log("two devices share a chain: ok");

// Device B registers itself, then leaves: device A gets the deletion.
const { deviceInfoTagHash } = await import("../src/sync.ts");
const dm = (await post(chain.header, getUpdatesRequest([{ type: T.DEVICE_INFO }]))).markers[0].token;
await post(chain.header, commitRequest(
  [{ idString: "d", version: 0, clientTagHash: await deviceInfoTagHash("device-B"), specifics: specifics(T.DEVICE_INFO, "PC B") }],
  "device-B", a.birthday));
const dm2 = (await post(chain.header, getUpdatesRequest([{ type: T.DEVICE_INFO, token: dm }]))).markers[0].token;
const leave = await fetch(`${base}/v2/leave/`, {
  method: "POST", headers: { authorization: chain.header, "content-type": "application/json" },
  body: JSON.stringify({ device: "device-B" }),
});
assert.deepEqual(await leave.json(), { removed: true });
const gone = await post(chain.header, getUpdatesRequest([{ type: T.DEVICE_INFO, token: dm2 }]));
assert.equal(gone.entries.length, 1);
assert.equal(gone.entries[0].deleted, true);
assert.equal((await fetch(`${base}/v2/leave/`, { method: "POST", body: "{}" })).status, 401);
console.log("a device that leaves is deleted for the others: ok");

// Bad tokens are refused.
const res = await fetch(`${base}/v2/command/`, { method: "POST", headers: { authorization: "Bearer nope" }, body: new Uint8Array() });
assert.equal(res.status, 401);
console.log("bad token refused: ok");

// MAX_NEW_CHAINS_PER_DAY=2: the second chain is admitted, the third is not.
const second = await makeToken();
assert.equal((await post(second.header, getUpdatesRequest([{ type: T.BOOKMARK }], { origin: 9 }))).errorCode, ErrorType.SUCCESS);
const third = await makeToken();
const refused = await post(third.header, getUpdatesRequest([{ type: T.BOOKMARK }], { origin: 9 }));
assert.equal(refused.errorCode, ErrorType.THROTTLED);
assert.match(refused.errorMessage ?? "", /Sign-ups are closed/);
console.log("sign-ups closed after the daily cap: ok —", refused.errorMessage);

// The existing chain keeps working.
assert.equal((await post(chain.header, getUpdatesRequest([{ type: T.BOOKMARK }]))).errorCode, ErrorType.SUCCESS);

// Public status for the browser's notice.
assert.deepEqual(await (await fetch(`${base}/v2/status`)).json(), { busy: false });

// Admin status.
const status = await (await fetch(`${base}/admin/status`, { headers: { authorization: "Bearer test-admin" } })).json();
console.log("admin status:", JSON.stringify(status));
assert.equal(status.chains, 2);
assert.equal((await fetch(`${base}/admin/status`)).status, 401);

// Deleting the chain frees its place.
assert.equal((await post(second.header, clearRequest())).errorCode, ErrorType.SUCCESS);
assert.equal((await post(second.header, getUpdatesRequest([{ type: T.BOOKMARK }]))).errorCode, ErrorType.DISABLED_BY_ADMIN);
const after = await (await fetch(`${base}/admin/status`, { headers: { authorization: "Bearer test-admin" } })).json();
assert.equal(after.chains, 1);
console.log("deleted chain is refused and its place freed: ok");
console.log("ALL OK");

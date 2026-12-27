// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Access tokens work as in Brave's go-sync (MPL-2.0): no account, no password.
// The browser derives an Ed25519 key pair from the 24-word code and sends
//   Authorization: Bearer base64(timestamp_hex|signature_hex|public_key_hex)
// where timestamp is the time in milliseconds as decimal text, signed with
// the private key. A token is valid for one day either side of now.
// The public key identifies the chain: devices with the same code share it.

export const TOKEN_MAX_AGE_MS = 24 * 60 * 60 * 1000;

const TOKEN_RE = /^([0-9a-fA-F]+)\|([0-9a-fA-F]+)\|([0-9a-fA-F]{64})$/;

function hexToBytes(hex: string): Uint8Array {
  if (hex.length % 2 !== 0) throw new Error("odd hex length");
  const out = new Uint8Array(hex.length / 2);
  for (let i = 0; i < out.length; i++) {
    const byte = Number.parseInt(hex.slice(i * 2, i * 2 + 2), 16);
    if (Number.isNaN(byte)) throw new Error("bad hex");
    out[i] = byte;
  }
  return out;
}

function base64Decode(s: string): string {
  // go-sync uses URL-safe base64; accept the standard alphabet too.
  const std = s.replace(/-/g, "+").replace(/_/g, "/");
  const padded = std + "=".repeat((4 - (std.length % 4)) % 4);
  return atob(padded);
}

export type AuthResult = { ok: true; chainId: string } | { ok: false; reason: string };

export async function authenticate(header: string | null, now = Date.now()): Promise<AuthResult> {
  if (!header || !header.startsWith("Bearer ")) return { ok: false, reason: "missing token" };
  let decoded: string;
  try {
    decoded = base64Decode(header.slice("Bearer ".length).trim());
  } catch {
    return { ok: false, reason: "bad base64" };
  }
  const m = TOKEN_RE.exec(decoded);
  if (!m) return { ok: false, reason: "bad token format" };
  const [, timestampHex, signatureHex, publicKeyHex] = m;

  let timestampBytes: Uint8Array, signature: Uint8Array, publicKey: Uint8Array;
  try {
    timestampBytes = hexToBytes(timestampHex);
    signature = hexToBytes(signatureHex);
    publicKey = hexToBytes(publicKeyHex);
  } catch {
    return { ok: false, reason: "bad hex" };
  }
  if (signature.length !== 64) return { ok: false, reason: "bad signature length" };

  const timestamp = Number(new TextDecoder().decode(timestampBytes));
  if (!Number.isSafeInteger(timestamp)) return { ok: false, reason: "bad timestamp" };
  if (Math.abs(now - timestamp) > TOKEN_MAX_AGE_MS) return { ok: false, reason: "token expired" };

  let valid = false;
  try {
    const key = await crypto.subtle.importKey("raw", publicKey, { name: "Ed25519" }, false, ["verify"]);
    valid = await crypto.subtle.verify({ name: "Ed25519" }, key, signature, timestampBytes);
  } catch {
    return { ok: false, reason: "bad public key" };
  }
  if (!valid) return { ok: false, reason: "signature verification failed" };
  return { ok: true, chainId: publicKeyHex.toLowerCase() };
}

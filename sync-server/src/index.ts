// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Elvind sync server: Chromium's sync protocol on Cloudflare Workers.
//
//   POST <base>/command/   the sync protocol (base: e.g. /v2, as in Brave)
//   POST <base>/leave/     {"device": cache GUID}: this device leaves the
//                          chain; its DEVICE_INFO is deleted for the others
//   GET  <base>/status     {"busy": bool}, public: today's usage is past
//                          CLOSE_SIGNUPS_AT (the browser shows a notice)
//   GET  /admin/status     usage and sign-up state      (ADMIN_TOKEN)
//   POST /admin/signups    {"open": true|false}         (ADMIN_TOKEN)
//
// Each sync chain is one Durable Object (ChainObject) with its own SQLite
// database, named after the chain's public key. RegistryObject admits new
// chains. See README.md and docs/adr/0007-sync.md.

import { DurableObject } from "cloudflare:workers";
import { authenticate } from "./auth.ts";
import { ErrorType, decodeClientToServerMessage, encodeClientToServerResponse } from "./proto.ts";
import { Registry, type RegistryConfig, utcDay } from "./registry.ts";
import { ChainStore, DEFAULT_LIMITS, deviceInfoTagHash, handleMessage, type Limits, removeDevice } from "./sync.ts";

export interface Env {
  CHAIN: DurableObjectNamespace<ChainObject>;
  REGISTRY: DurableObjectNamespace<RegistryObject>;
  DAILY_REQUEST_LIMIT?: string;
  CLOSE_SIGNUPS_AT?: string;
  MAX_CHAINS?: string;
  MAX_NEW_CHAINS_PER_DAY?: string;
  HISTORY_ENABLED?: string;
  ADMIN_TOKEN?: string;
  CF_API_TOKEN?: string;
  CF_ACCOUNT_ID?: string;
  IP_LIMIT_SYNC?: RateLimit;
  IP_LIMIT_PUBLIC?: RateLimit;
}

// True when this IP is over its limit. A missing binding or an error lets the
// request through: the per-chain limits still apply behind it.
async function overIpLimit(limiter: RateLimit | undefined, request: Request): Promise<boolean> {
  if (!limiter) return false;
  const ip = request.headers.get("cf-connecting-ip") ?? "unknown";
  try {
    return !(await limiter.limit({ key: ip })).success;
  } catch {
    return false;
  }
}

const TOO_MANY = () => new Response("too many requests", { status: 429, headers: { "retry-after": "60" } });

// The busy flag, kept in this Worker instance for a minute so that repeated
// calls to the public /status do not reach the registry each time.
let busyCache: { busy: boolean; until: number } | null = null;

const MAX_BODY_BYTES = 5 * 1024 * 1024;
const PROTOBUF = { "content-type": "application/octet-stream" };

// Per-chain request limits, counted in memory: a chain that floods the server
// would otherwise use up the free plan for everyone. Normal use is well below.
const BURST_WINDOW_MS = 10 * 60 * 1000;
const MAX_REQUESTS_PER_BURST = 300;
const MAX_REQUESTS_PER_DAY = 3000;

function registryConfig(env: Env): RegistryConfig {
  return {
    maxChains: Number(env.MAX_CHAINS ?? 300),
    maxNewChainsPerDay: Number(env.MAX_NEW_CHAINS_PER_DAY ?? 30),
    dailyRequestLimit: Number(env.DAILY_REQUEST_LIMIT ?? 100_000),
    closeSignupsAt: Number(env.CLOSE_SIGNUPS_AT ?? 0.8),
  };
}

function limits(env: Env): Limits {
  return { ...DEFAULT_LIMITS, historyEnabled: env.HISTORY_ENABLED === "true" };
}

function protoResponse(errorCode: number, errorMessage: string, throttleDelaySeconds?: number): Response {
  return new Response(encodeClientToServerResponse({ errorCode, errorMessage, throttleDelaySeconds }),
    { headers: PROTOBUF });
}

function secondsToUtcMidnight(now: number): number {
  const next = new Date(now);
  next.setUTCHours(24, 0, 0, 0);
  return Math.ceil((next.getTime() - now) / 1000);
}

// ---------------------------------------------------------------- chain

export class ChainObject extends DurableObject<Env> {
  private burstStart = 0;
  private burstCount = 0;
  private day = "";
  private dayCount = 0;

  private throttled(now: number): number | null {
    if (now - this.burstStart > BURST_WINDOW_MS) {
      this.burstStart = now;
      this.burstCount = 0;
    }
    const today = utcDay(now);
    if (today !== this.day) {
      this.day = today;
      this.dayCount = 0;
    }
    this.burstCount++;
    this.dayCount++;
    if (this.dayCount > MAX_REQUESTS_PER_DAY) return secondsToUtcMidnight(now);
    if (this.burstCount > MAX_REQUESTS_PER_BURST) {
      return Math.ceil((this.burstStart + BURST_WINDOW_MS - now) / 1000);
    }
    return null;
  }

  async fetch(request: Request): Promise<Response> {
    const now = Date.now();
    const wait = this.throttled(now);
    if (new URL(request.url).pathname === "/leave") {
      if (wait !== null) return new Response("too many requests", { status: 429 });
      const { tag } = (await request.json()) as { tag: string };
      const sql = this.ctx.storage.sql;
      const removed = ChainStore.exists(sql) &&
        this.ctx.storage.transactionSync(() => removeDevice(new ChainStore(sql), tag, now));
      return Response.json({ removed });
    }
    if (wait !== null) return protoResponse(ErrorType.THROTTLED, "Too many requests from this sync chain.", wait);

    let msg;
    try {
      msg = decodeClientToServerMessage(new Uint8Array(await request.arrayBuffer()));
    } catch {
      return new Response("bad request", { status: 400 });
    }

    const sql = this.ctx.storage.sql;
    if (!ChainStore.exists(sql)) {
      const registry = this.env.REGISTRY.get(this.env.REGISTRY.idFromName("global"));
      const admitted = await registry.admit();
      if (!admitted.ok) {
        // New sign-ups are closed: the browser shows this and retries later.
        return protoResponse(ErrorType.THROTTLED, `Sign-ups are closed: ${admitted.reason}.`, 6 * 60 * 60);
      }
      new ChainStore(sql).create(now);
    }

    const store = new ChainStore(sql);
    const wasDeleted = store.state().disabled;
    const { response, chainDeleted } = this.ctx.storage.transactionSync(
      () => handleMessage(store, msg, limits(this.env)),
    );
    if (chainDeleted && !wasDeleted) {
      await this.env.REGISTRY.get(this.env.REGISTRY.idFromName("global")).release();
    }
    return new Response(encodeClientToServerResponse(response), { headers: PROTOBUF });
  }
}

// ---------------------------------------------------------------- registry

export class RegistryObject extends DurableObject<Env> {
  private registry(): Registry {
    return new Registry(this.ctx.storage.sql, registryConfig(this.env));
  }
  admit() { return this.registry().admit(); }
  release() { this.registry().release(); }
  status() { return this.registry().status(); }
  setSignupsOpen(open: boolean) { this.registry().setManualClosed(!open); return this.registry().status(); }
  reportUsage(requests: number) { this.registry().reportUsage(requests); }
}

// ---------------------------------------------------------------- worker

async function readBody(request: Request): Promise<Uint8Array | null> {
  let stream = request.body;
  if (!stream) return new Uint8Array(0);
  if (request.headers.get("content-encoding") === "gzip") {
    stream = stream.pipeThrough(new DecompressionStream("gzip"));
  }
  const reader = stream.getReader();
  const parts: Uint8Array[] = [];
  let total = 0;
  for (;;) {
    const { done, value } = await reader.read();
    if (done) break;
    total += value.length;
    if (total > MAX_BODY_BYTES) return null;
    parts.push(value);
  }
  const out = new Uint8Array(total);
  let pos = 0;
  for (const p of parts) { out.set(p, pos); pos += p.length; }
  return out;
}

function isAdmin(request: Request, env: Env): boolean {
  return !!env.ADMIN_TOKEN && request.headers.get("authorization") === `Bearer ${env.ADMIN_TOKEN}`;
}

async function usageToday(env: Env, now: number): Promise<number | null> {
  if (!env.CF_API_TOKEN || !env.CF_ACCOUNT_ID) return null;
  const start = new Date(now);
  start.setUTCHours(0, 0, 0, 0);
  const query = `query($account: string!, $start: Time!, $end: Time!) {
    viewer { accounts(filter: { accountTag: $account }) {
      workersInvocationsAdaptive(limit: 100, filter: { scriptName: "elvind-sync", datetime_geq: $start, datetime_leq: $end }) {
        sum { requests }
      } } } }`;
  const res = await fetch("https://api.cloudflare.com/client/v4/graphql", {
    method: "POST",
    headers: { authorization: `Bearer ${env.CF_API_TOKEN}`, "content-type": "application/json" },
    body: JSON.stringify({ query, variables: {
      account: env.CF_ACCOUNT_ID, start: start.toISOString(), end: new Date(now).toISOString() } }),
  });
  if (!res.ok) return null;
  type Body = { data?: { viewer?: { accounts?: { workersInvocationsAdaptive?: { sum?: { requests?: number } }[] }[] } } };
  const body = (await res.json()) as Body;
  const rows = body.data?.viewer?.accounts?.[0]?.workersInvocationsAdaptive;
  if (!rows) return null;
  return rows.reduce((n, r) => n + (r.sum?.requests ?? 0), 0);
}

export default {
  async fetch(request: Request, env: Env): Promise<Response> {
    const url = new URL(request.url);
    const registry = () => env.REGISTRY.get(env.REGISTRY.idFromName("global"));

    if (url.pathname.startsWith("/admin/")) {
      if (!isAdmin(request, env)) return new Response("unauthorized", { status: 401 });
      if (url.pathname === "/admin/status" && request.method === "GET") {
        return Response.json(await registry().status());
      }
      if (url.pathname === "/admin/signups" && request.method === "POST") {
        const { open } = (await request.json()) as { open?: boolean };
        if (typeof open !== "boolean") return new Response("expected {\"open\": true|false}", { status: 400 });
        return Response.json(await registry().setSignupsOpen(open));
      }
      return new Response("not found", { status: 404 });
    }

    if (request.method === "POST" && /\/command\/?$/.test(url.pathname)) {
      if (await overIpLimit(env.IP_LIMIT_SYNC, request)) return TOO_MANY();
      const auth = await authenticate(request.headers.get("authorization"));
      if (!auth.ok) return new Response(auth.reason, { status: 401 });
      const body = await readBody(request);
      if (body === null) return new Response("payload too large", { status: 413 });
      const chain = env.CHAIN.get(env.CHAIN.idFromName(auth.chainId));
      return chain.fetch("https://chain/command", { method: "POST", body });
    }

    if (request.method === "POST" && /\/leave\/?$/.test(url.pathname)) {
      if (await overIpLimit(env.IP_LIMIT_SYNC, request)) return TOO_MANY();
      const auth = await authenticate(request.headers.get("authorization"));
      if (!auth.ok) return new Response(auth.reason, { status: 401 });
      let device: unknown;
      try {
        ({ device } = (await request.json()) as { device?: unknown });
      } catch {
        device = undefined;
      }
      if (typeof device !== "string" || device.length === 0 || device.length > 128) {
        return new Response("expected {\"device\": cache GUID}", { status: 400 });
      }
      const chain = env.CHAIN.get(env.CHAIN.idFromName(auth.chainId));
      const tag = await deviceInfoTagHash(device);
      return chain.fetch("https://chain/leave", { method: "POST", body: JSON.stringify({ tag }) });
    }

    if (request.method === "GET" && /\/status\/?$/.test(url.pathname)) {
      if (await overIpLimit(env.IP_LIMIT_PUBLIC, request)) return TOO_MANY();
      const now = Date.now();
      if (!busyCache || busyCache.until < now) {
        busyCache = { busy: (await registry().status()).busy, until: now + 60_000 };
      }
      return Response.json({ busy: busyCache.busy }, { headers: { "cache-control": "public, max-age=300" } });
    }

    if (request.method === "GET" && url.pathname === "/") {
      return new Response("Elvind sync server\n", { headers: { "content-type": "text/plain" } });
    }
    return new Response("not found", { status: 404 });
  },

  async scheduled(_controller: ScheduledController, env: Env): Promise<void> {
    const now = Date.now();
    const requests = await usageToday(env, now);
    if (requests !== null) await env.REGISTRY.get(env.REGISTRY.idFromName("global")).reportUsage(requests);
  },
} satisfies ExportedHandler<Env>;

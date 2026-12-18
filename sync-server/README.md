# Elvind sync server

Sync between devices for Elvind ([ADR 7](../docs/adr/0007-sync.md)):
Chromium's own sync protocol, served by a Cloudflare Worker on the **free
plan**, with one Durable Object (and its own SQLite database) per sync chain.

- **No account.** Devices join a chain with a 24-word code. The browser
  derives an Ed25519 key from it and signs a token with the current time;
  the public key names the chain (same token format as Brave's
  [go-sync](https://github.com/brave/go-sync), MPL-2.0).
- **End-to-end encrypted.** The browser encrypts every item with a key
  derived from the code (Chromium's custom passphrase) before sending it.
  The server stores opaque bytes, plus ids, versions and times.
- **Free plan limits** (December 2026): 100,000 requests a day, 100,000 rows
  written a day, 5 GB in total. Devices poll every 15 minutes.

## What protects the free plan

| Limit | Value | Where |
| --- | --- | --- |
| New chains when today's requests pass 80% of the free limit | refused until the next UTC day | `registry.ts`, hourly check |
| Chains in total | 300 (`MAX_CHAINS`) | `registry.ts` |
| New chains per UTC day | 30 (`MAX_NEW_CHAINS_PER_DAY`) | `registry.ts` |
| Sign-ups closed by hand | `POST /admin/signups {"open": false}` | `index.ts` |
| Requests per chain | 300 per 10 minutes, 3,000 per day | `index.ts` |
| Devices per chain | 20 | `sync.ts` |
| Items per chain | 50,000 | `sync.ts` |
| Storage per chain | 30 MB, 512 KB per item | `sync.ts` |
| History | not stored (`HISTORY_ENABLED = "false"`) | `sync.ts` |

When sign-ups are closed, existing chains keep working: only new chains are
refused (decision of 2026-12-18).

## Develop

```sh
npm install
npm test                 # unit tests (Node 22, node:sqlite)
npx wrangler dev         # local server on http://127.0.0.1:8787
node --experimental-transform-types test/e2e.ts http://127.0.0.1:8787
```

For the end-to-end test, create `.dev.vars` with `ADMIN_TOKEN=test-admin` and
`MAX_NEW_CHAINS_PER_DAY=2`.

## Deploy

1. Create a free Cloudflare account (no credit card needed).
2. `npx wrangler login`, then `npm run deploy`. The server answers at
   `https://elvind-sync.<account>.workers.dev`; the browser uses
   `https://elvind-sync.<account>.workers.dev/v2`.
3. Secrets: `npx wrangler secret put ADMIN_TOKEN` (a long random string),
   and for the hourly usage check `CF_ACCOUNT_ID` and `CF_API_TOKEN`
   (a token with the "Account Analytics: Read" permission only).

## Admin

```sh
curl -H "Authorization: Bearer $ADMIN_TOKEN" https://…/admin/status
curl -X POST -H "Authorization: Bearer $ADMIN_TOKEN" -d '{"open": false}' https://…/admin/signups
```

## Busy notice

`GET /v2/status` is public and answers `{"busy": true}` once today's usage
passed `CLOSE_SIGNUPS_AT` of the free requests (needs `CF_API_TOKEN`). The
browser reads it on the Sync settings page and shows a discreet notice that
sync may not work well because the servers are busy. It resets at 00:00 UTC.

## Abuse limits

Before any Durable Object is reached, each IP may send 120 sync requests and
10 `/status` requests a minute (Workers rate limiting binding, per
Cloudflare location); above that the answer is 429. `/status` also keeps the
busy flag in memory for a minute. Rejected requests still count as Worker
requests: real protection against floods needs a custom domain with a
Cloudflare rate limiting rule in front of the Worker.

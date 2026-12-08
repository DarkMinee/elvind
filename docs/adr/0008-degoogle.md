# 8. De-Google

Date: 2026-12-08. Status: accepted; stage 1 done, stages 2 and 3 planned.

## Context

Chromium is built by Google and several of its services talk to Google's
servers. Many of them only work with Google API keys, which Elvind does not
have and will not ask for, so in an Elvind build they stay silent. Others work
without a key and send requests to Google by default. Elvind should not send
anything to Google unless the person chooses a Google service.

## Inventory

| Service | Talks to Google in Elvind? | Plan |
|---|---|---|
| Default search engine | Yes, Google was the default | Stage 1: DuckDuckGo |
| Translate | Yes, when a page is translated | Stage 1: off by default |
| Safe Browsing | No: needs an API key | Stage 3: another list provider |
| Sign-in and sync | No: needs an API key; the menus still show "Sign in" and "You and Google" | Stage 2: hide them; sync is ADR 7 |
| Component updater (CRLSet, certificate lists, Widevine, …) | Yes: `update.googleapis.com` | Stage 3: own update server, together with Elvind's updates |
| Spellcheck dictionaries | Yes: downloaded from Google the first time | Stage 2: host the dictionaries ourselves |
| AI features (Gemini in Chrome, AI Mode, Lens) | No: need an API key and Google as search engine | Stage 2: turn the features off |
| Variations (field trials), metrics, crash reports | No: off in non-Google builds | Keep checking at each Chromium update |
| Push messages (GCM) | Only when a site uses web push | Stage 3: decide, as other browsers did |

## Decision

Stage 1 (done):

- DuckDuckGo is the default search engine. Google and the other engines of the
  country stay in Settings > Search engine. Patch:
  `elvind/default-search-duckduckgo.patch`.
- The offer to translate pages is off by default; it can be turned on in
  Settings > Languages. Patch: `elvind/translate-off-by-default.patch`.

Stage 2: hide sign-in, "You and Google" and the AI features; one list of
features turned off in the code, applied at startup, so each Chromium update
can be checked against it; spellcheck dictionaries from our own server.

Stage 3: component updates and Safe Browsing with our own servers or other
providers, together with Elvind's own updates (phase 5).

## Consequences

- A person who wants Google can choose it in Settings; nothing is removed.
- Each Chromium update can add new services: the inventory above is checked
  at every update.

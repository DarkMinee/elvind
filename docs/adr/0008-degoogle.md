# 8. De-Google

Date: 2026-12-08. Status: accepted; stages 1 and 2 done, stage 3 planned.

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
| Sign-in and sync | No: needs an API key; the menus still showed "Sign in" and "You and Google" | Stage 2: sign-in off, "You and Google" is "Profile"; sync is ADR 7 |
| Component updater (CRLSet, certificate lists, Widevine, …) | Yes: `update.googleapis.com` | Stage 3: own update server, together with Elvind's updates |
| Spellcheck dictionaries | Yes: downloaded from Google the first time | Stage 3: host the dictionaries ourselves |
| AI features (Gemini in Chrome, AI Mode, Lens, Help me write) | No: need an API key and Google as search engine | Stage 2: Gemini, Lens and Help me write off; AI Mode needs Google as search engine and Google's servers |
| Variations (field trials), metrics, crash reports | No: off in non-Google builds | Keep checking at each Chromium update |
| Push messages (GCM) | Only when a site uses web push | Stage 3: decide, as other browsers did |

## Decision

Stage 1 (done):

- DuckDuckGo is the default search engine. Google and the other engines of the
  country stay in Settings > Search engine. Patch:
  `elvind/default-search-duckduckgo.patch`.
- The offer to translate pages is off by default; it can be turned on in
  Settings > Languages. Patch: `elvind/translate-off-by-default.patch`.

Stage 2 (done):

- Google sign-in is off by default, so the profile menu and Settings do not
  offer to sign in or turn on sync; it can be turned on in Settings >
  Profile > Sync and Google services. Patch: `elvind/signin-off-by-default.patch`.
- "You and Google" in Settings is called "Profile".
- No "AI in Chrome" page in Settings: everything on it (Gemini, AI
  suggestions, Skills, Google Search AI Mode and connected Google apps) is a
  Google service. Patch: `elvind/settings-no-ai-page.patch`.
- One list of features turned off at startup,
  `browser/degoogle/disabled_features.h` (Gemini in Chrome, Lens, Help me
  write), checked at each Chromium update. A feature named in
  `--enable-features` stays on. Patch: `elvind/degoogle-disabled-features.patch`.

Stage 3: spellcheck dictionaries, component updates and Safe Browsing with
our own servers or other providers, together with Elvind's own updates
(phase 5).

## Consequences

- A person who wants Google can choose it in Settings; nothing is removed.
- Each Chromium update can add new services: the inventory above is checked
  at every update.

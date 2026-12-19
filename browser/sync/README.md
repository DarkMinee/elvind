# Sync in the browser (ADR 7)

The browser half of sync; the server is `sync-server/` (PR #10).

Done:

- `sync_code.*`: the 24-word code (BIP39, checked against the official test
  vectors), the Ed25519 key that signs access tokens (HKDF-SHA512 from the
  code), and the token in the format the server expects.

Plan, one patch per Chromium file:

1. (done) `components/sync/service/sync_auth_manager.*`: when a sync code is set,
   the sync account is the chain (its public key) and access tokens are
   signed locally instead of asking Google.
2. (done) `components/sync/service/sync_service_impl.cc` + `sync_prefs.cc`: at start, decrypt the
   code from the `elvind.sync.code` pref with OSCryptAsync and give it to
   the auth manager; once the engine runs, set the code as the custom
   passphrase (first device) or as the decryption passphrase (other devices).
3. (done) `components/sync/base/sync_util.cc`: Elvind's server is the default sync
   URL (`--sync-url` still overrides it).
4. (done, `elvind_sync_handler.*` + `sync-settings-*` patches) Settings, Sync page: create a chain (shows the 24 words and a QR code),
   join with the words, list of devices, data types (bookmarks, passwords,
   settings, extensions, reading list, open tabs). **History**: switch shown
   but disabled, labelled "Coming soon". Leave the chain.
5. Later: delete the chain for every device (needs ClearServerData from the
   engine), QR scanning on Android.

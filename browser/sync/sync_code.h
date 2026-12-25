// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The 24-word sync code (ADR 7). The first device makes 32 random bytes and
// shows them as 24 BIP39 words; other devices join by typing them.
// From the same bytes come:
//  - an Ed25519 key pair that signs the access tokens; its public key names
//    the chain on the server (token format of Brave's go-sync, MPL-2.0);
//  - the passphrase that encrypts every synced item on the device
//    (Chromium's custom passphrase); it never leaves the device.

#ifndef ELVIND_SYNC_SYNC_CODE_H_
#define ELVIND_SYNC_SYNC_CODE_H_

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace elvind::sync {

// Profile pref with the 24 words, encrypted with OSCryptAsync and base64.
inline constexpr char kSyncCodePref[] = "elvind.sync.code";

inline constexpr size_t kSeedSize = 32;
inline constexpr size_t kWordCount = 24;

using Seed = std::array<uint8_t, kSeedSize>;

struct AuthKeys {
  std::array<uint8_t, 32> public_key;
  std::array<uint8_t, 64> private_key;
};

// 32 random bytes for a new chain.
Seed NewSeed();

// The 24 words for a seed, lowercase, separated by single spaces.
std::string SeedToWords(const Seed& seed);

// The seed for 24 words: case and extra spaces do not matter. Empty if a
// word is unknown, the count is wrong or the checksum does not match.
std::optional<Seed> WordsToSeed(std::string_view words);

// The words in their normal form (lowercase, single spaces), or empty if they
// are not a valid code. This is the passphrase that encrypts the data.
std::optional<std::string> NormalizeWords(std::string_view words);

AuthKeys DeriveAuthKeys(const Seed& seed);

// The chain id the server sees: the public key in lowercase hex.
std::string ChainId(const AuthKeys& keys);

// base64(timestamp_hex|signature_hex|public_key_hex), where timestamp is the
// time in milliseconds as decimal text.
std::string MakeAccessToken(const AuthKeys& keys, int64_t unix_millis);

}  // namespace elvind::sync

#endif  // ELVIND_SYNC_SYNC_CODE_H_

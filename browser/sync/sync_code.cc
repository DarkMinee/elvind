// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/sync/sync_code.h"

#include <algorithm>
#include <vector>

#include "base/base64.h"
#include "base/check.h"
#include "base/containers/span.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "crypto/random.h"
#include "crypto/sha2.h"
#include "elvind/sync/bip39_wordlist.h"
#include "third_party/boringssl/src/include/openssl/curve25519.h"
#include "third_party/boringssl/src/include/openssl/digest.h"
#include "third_party/boringssl/src/include/openssl/hkdf.h"

namespace elvind::sync {

namespace {

// HKDF parameters for the signing key. Changing them moves every chain to a
// new id on the server, so they never change.
constexpr std::string_view kAuthSalt = "elvind-sync-v1";
constexpr std::string_view kAuthInfo = "elvind-sync-auth-key";

std::optional<uint16_t> WordIndex(std::string_view word) {
  // The BIP39 English list is sorted.
  auto it = std::lower_bound(kBip39English.begin(), kBip39English.end(), word);
  if (it == kBip39English.end() || *it != word) {
    return std::nullopt;
  }
  return static_cast<uint16_t>(it - kBip39English.begin());
}

}  // namespace

Seed NewSeed() {
  Seed seed;
  crypto::RandBytes(seed);
  return seed;
}

std::string SeedToWords(const Seed& seed) {
  // 256 bits of entropy + 8 bits of checksum (first byte of SHA-256) = 264
  // bits = 24 words of 11 bits.
  std::array<uint8_t, kSeedSize + 1> bits;
  std::copy(seed.begin(), seed.end(), bits.begin());
  bits[kSeedSize] = crypto::SHA256Hash(seed)[0];

  std::string out;
  for (size_t w = 0; w < kWordCount; ++w) {
    uint32_t index = 0;
    for (size_t b = 0; b < 11; ++b) {
      const size_t bit = w * 11 + b;
      index = (index << 1) | ((bits[bit / 8] >> (7 - bit % 8)) & 1);
    }
    if (w) {
      out += ' ';
    }
    out += kBip39English[index];
  }
  return out;
}

std::optional<Seed> WordsToSeed(std::string_view words) {
  const std::string lower = base::ToLowerASCII(words);
  const std::vector<std::string_view> parts = base::SplitStringPiece(
      lower, base::kWhitespaceASCII, base::TRIM_WHITESPACE,
      base::SPLIT_WANT_NONEMPTY);
  if (parts.size() != kWordCount) {
    return std::nullopt;
  }
  std::array<uint8_t, kSeedSize + 1> bits = {};
  for (size_t w = 0; w < kWordCount; ++w) {
    const std::optional<uint16_t> index = WordIndex(parts[w]);
    if (!index) {
      return std::nullopt;
    }
    for (size_t b = 0; b < 11; ++b) {
      const size_t bit = w * 11 + b;
      if ((*index >> (10 - b)) & 1) {
        bits[bit / 8] |= 1 << (7 - bit % 8);
      }
    }
  }
  Seed seed;
  std::copy(bits.begin(), bits.begin() + kSeedSize, seed.begin());
  if (crypto::SHA256Hash(seed)[0] != bits[kSeedSize]) {
    return std::nullopt;
  }
  return seed;
}

std::optional<std::string> NormalizeWords(std::string_view words) {
  const std::optional<Seed> seed = WordsToSeed(words);
  if (!seed) {
    return std::nullopt;
  }
  return SeedToWords(*seed);
}

AuthKeys DeriveAuthKeys(const Seed& seed) {
  std::array<uint8_t, 32> key_seed;
  CHECK(HKDF(key_seed.data(), key_seed.size(), EVP_sha512(), seed.data(),
             seed.size(), reinterpret_cast<const uint8_t*>(kAuthSalt.data()),
             kAuthSalt.size(), reinterpret_cast<const uint8_t*>(kAuthInfo.data()),
             kAuthInfo.size()));
  AuthKeys keys;
  ED25519_keypair_from_seed(keys.public_key.data(), keys.private_key.data(),
                            key_seed.data());
  return keys;
}

std::string ChainId(const AuthKeys& keys) {
  return base::ToLowerASCII(base::HexEncode(keys.public_key));
}

std::string MakeAccessToken(const AuthKeys& keys, int64_t unix_millis) {
  const std::string timestamp = base::NumberToString(unix_millis);
  std::array<uint8_t, 64> signature;
  CHECK(ED25519_sign(signature.data(),
                     reinterpret_cast<const uint8_t*>(timestamp.data()),
                     timestamp.size(), keys.private_key.data()));
  const std::string token = base::HexEncode(base::as_byte_span(timestamp)) +
                            "|" + base::HexEncode(signature) + "|" +
                            base::HexEncode(keys.public_key);
  return base::Base64Encode(token);
}

}  // namespace elvind::sync

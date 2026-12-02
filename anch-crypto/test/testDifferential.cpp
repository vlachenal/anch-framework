/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2012 Vincent Lachenal

  This file is part of ANCH Framework.

  ANCH Framework is free software: you can redistribute it and/or modify
  it under the terms of the GNU Lesser General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  ANCH Framework is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU Lesser General Public License for more details.

  You should have received a copy of the GNU Lesser General Public License
  along with ANCH Framework.  If not, see <https://www.gnu.org/licenses/>.
*/
#include "crypto/aead.hpp"
#include "crypto/bytes.hpp"
#include "crypto/digest.hpp"
#include "crypto/experimental.hpp"
#include "crypto/kdf.hpp"
#include "crypto/mac.hpp"
#include "crypto/openssl.hpp"
#include "crypto/secretKey.hpp"

#include <algorithm>
#include <cstddef>
#include <format>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::crypto::Aead;
using anch::crypto::Digest;
using anch::crypto::Experimental;
using anch::crypto::Hkdf;
using anch::crypto::Hmac;
using anch::crypto::Kdf;
using anch::crypto::Mac;
using anch::crypto::OpenSSL;
using anch::crypto::SecretKey;
using anch::crypto::toHex;

// Differential tests: the experimental backend gives the same results as OpenSSL. Inputs are pseudorandom with a
// fixed seed (failures are reproducible).


// Helpers +
/*!
 * Pseudorandom generator of the tests (fixed seed)
 *
 * \return the generator
 */
std::mt19937_64&
generator() {
  static std::mt19937_64 engine(20261202);
  return engine;
}

/*!
 * Pseudorandom number
 *
 * \param min the minimum
 * \param max the maximum
 *
 * \return the number
 */
std::size_t
number(std::size_t min, std::size_t max) {
  return std::uniform_int_distribution<std::size_t>(min, max)(generator());
}

/*!
 * Pseudorandom bytes
 *
 * \param size the number of bytes
 *
 * \return the bytes
 */
std::vector<std::byte>
bytes(std::size_t size) {
  std::vector<std::byte> data(size);
  for(std::byte& byte : data) {
    byte = static_cast<std::byte>(number(0, 255));
  }
  return data;
}

/*!
 * Add data in pseudorandom chunks
 *
 * \param target the digest or MAC
 * \param data the data
 */
template<typename T>
void
updateInChunks(T& target, std::span<const std::byte> data) {
  std::size_t offset = 0;
  while(offset < data.size()) {
    std::size_t size = std::min(number(0, 200), data.size() - offset);
    target.update(data.subspan(offset, size));
    offset += size;
  }
}

/*!
 * Check that both backends give the same bytes
 *
 * \param what the compared value
 * \param experimental the experimental backend result
 * \param openssl the OpenSSL backend result
 */
void
checkSame(std::string_view what, std::span<const std::byte> experimental, std::span<const std::byte> openssl) {
  if(std::ranges::equal(experimental, openssl)) {
    return;
  }
  // First different byte and the 32 first bytes (large outputs are not written)
  auto [left, right] = std::ranges::mismatch(experimental, openssl);
  std::size_t index = static_cast<std::size_t>(left - experimental.begin());
  anch::ut::assertThat(false, "{}: {} and {} bytes, first difference at byte {}: experimental {}..., OpenSSL {}...",
		       what, experimental.size(), openssl.size(), index,
		       toHex(experimental.first(std::min(std::size_t{32}, experimental.size()))),
		       toHex(openssl.first(std::min(std::size_t{32}, openssl.size()))));
}
// Helpers -


// Digests +
/*!
 * Compare digests of every size from 0 to 3 blocks, then of large data, added in one or several chunks
 *
 * \param name the algorithm name
 */
template<typename A>
void
compareDigest(std::string_view name) {
  std::vector<std::size_t> sizes;
  for(std::size_t size = 0 ; size <= 3 * A::blockSize + 1 ; ++size) {
    sizes.push_back(size);
  }
  sizes.push_back(100000);
  Digest<A, Experimental> experimental;
  for(std::size_t size : sizes) {
    std::vector<std::byte> data = bytes(size);
    auto expected = Digest<A, OpenSSL>::of(data);
    updateInChunks(experimental, data);
    checkSame(std::format("{} of {} bytes", name, size), experimental.finish(), expected);
  }
}

void
testDigests() {
  compareDigest<anch::crypto::Md5>("MD5");
  compareDigest<anch::crypto::Sha1>("SHA-1");
  compareDigest<anch::crypto::Sha224>("SHA-224");
  compareDigest<anch::crypto::Sha256>("SHA-256");
  compareDigest<anch::crypto::Sha384>("SHA-384");
  compareDigest<anch::crypto::Sha512>("SHA-512");
}
// Digests -


// HMAC +
/*!
 * Compare HMAC with keys of 0 to 2 blocks + 44 bytes (hashed when longer than a block)
 *
 * \param name the algorithm name
 */
template<typename H>
void
compareHmac(std::string_view name) {
  for(std::size_t keySize = 0 ; keySize <= 2 * H::blockSize + 44 ; ++keySize) {
    SecretKey key(bytes(keySize));
    Mac<Hmac<H>, Experimental> experimental(key);
    Mac<Hmac<H>, OpenSSL> openssl(key);
    // Two messages: the key is kept after finish
    for(int message = 0 ; message < 2 ; ++message) {
      std::vector<std::byte> data = bytes(number(0, 3 * H::blockSize));
      updateInChunks(experimental, data);
      openssl.update(data);
      checkSame(std::format("HMAC-{} key of {} bytes, message {}", name, keySize, message),
		experimental.finish(), openssl.finish());
    }
  }
}

void
testHmac() {
  compareHmac<anch::crypto::Md5>("MD5");
  compareHmac<anch::crypto::Sha1>("SHA1");
  compareHmac<anch::crypto::Sha224>("SHA224");
  compareHmac<anch::crypto::Sha256>("SHA256");
  compareHmac<anch::crypto::Sha384>("SHA384");
  compareHmac<anch::crypto::Sha512>("SHA512");
}
// HMAC -


// HKDF +
/*!
 * Compare HKDF with sizes from 1 to 255 blocks, with and without salt and info
 *
 * \param name the algorithm name
 */
template<typename H>
void
compareHkdf(std::string_view name) {
  for(int i = 0 ; i < 200 ; ++i) {
    SecretKey secret(bytes(number(0, 100)));
    std::vector<std::byte> salt = bytes(number(0, 1) * number(1, 100));
    std::vector<std::byte> info = bytes(number(0, 1) * number(1, 100));
    std::size_t size = (i == 0) ? 255 * H::size : number(1, 4 * H::size + 1);
    SecretKey experimental = Kdf<Hkdf<H>, Experimental>::derive(secret, size, salt, info);
    SecretKey openssl = Kdf<Hkdf<H>, OpenSSL>::derive(secret, size, salt, info);
    checkSame(std::format("HKDF-{} of {} bytes (salt {}, info {})", name, size, salt.size(), info.size()),
	      experimental.bytes(), openssl.bytes());
  }
}

void
testHkdf() {
  compareHkdf<anch::crypto::Sha1>("SHA1");
  compareHkdf<anch::crypto::Sha256>("SHA256");
  compareHkdf<anch::crypto::Sha512>("SHA512");
}
// HKDF -


// AEAD +
/*!
 * Compare sealed messages of every size from 0 to 3 blocks + 1 and of large messages: same ciphertext and tag, each
 * backend opens the messages of the other, both refuse the same modified messages
 *
 * \param name the algorithm name
 */
template<typename A>
void
compareAead(std::string_view name) {
  SecretKey key(bytes(A::keySize));
  Aead<A, Experimental> experimental(key);
  Aead<A, OpenSSL> openssl(key);
  std::vector<std::size_t> sizes;
  for(std::size_t size = 0 ; size <= 49 ; ++size) {
    sizes.push_back(size);
  }
  sizes.push_back(100000);
  for(std::size_t size : sizes) {
    std::string what = std::format("{} {} bytes", name, size);
    typename Aead<A, OpenSSL>::Nonce nonce;
    std::ranges::copy(bytes(A::nonceSize), nonce.begin());
    std::vector<std::byte> message = bytes(size);
    std::vector<std::byte> aad = bytes(number(0, 40));
    auto sealedExperimental = experimental.sealWithNonce(nonce, message, aad);
    auto sealedOpenssl = openssl.sealWithNonce(nonce, message, aad);
    checkSame(what, sealedExperimental, sealedOpenssl);
    // Random nonces: each backend opens the messages of the other
    auto opened = openssl.open(experimental.seal(message, aad), aad);
    anch::ut::assertThat(opened.has_value() && *opened == message, "{}: opened by OpenSSL", what);
    opened = experimental.open(openssl.seal(message, aad), aad);
    anch::ut::assertThat(opened.has_value() && *opened == message, "{}: opened by experimental", what);
    // Modified messages are refused by both
    if(size <= 49) {
      for(std::size_t i = 0 ; i < sealedOpenssl.size() ; ++i) {
	auto modified = sealedOpenssl;
	modified[i] ^= static_cast<std::byte>(number(1, 255));
	anch::ut::assertThat(!experimental.openWithNonce(nonce, modified, aad).has_value()
			     && !openssl.openWithNonce(nonce, modified, aad).has_value(),
			     "{}: byte {} modified", what, i);
      }
    }
  }
}

void
testAead() {
  compareAead<anch::crypto::Aes128Gcm>("AES-128-GCM");
  compareAead<anch::crypto::Aes256Gcm>("AES-256-GCM");
}
// AEAD -


void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH crypto differential tests")
    .description("Compare the experimental backend with OpenSSL on pseudorandom inputs")
    .add("digests", testDigests)
    .add("hmac", testHmac)
    .add("hkdf", testHkdf)
    .add("aead", testAead)
    ;
}

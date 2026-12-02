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
#include "crypto/error.hpp"
#include "crypto/kdf.hpp"
#include "crypto/mac.hpp"
#include "crypto/openssl.hpp"
#ifdef ANCH_TEST_EXPERIMENTAL
#include "crypto/experimental.hpp"
#endif
#include "crypto/random.hpp"
#include "crypto/secretKey.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::crypto::Aead;
using anch::crypto::AeadError;
using anch::crypto::Aes128Gcm;
using anch::crypto::Aes256Gcm;
using anch::crypto::ChaCha20Poly1305;
using anch::crypto::CryptoError;
using anch::crypto::Digest;
using anch::crypto::Hkdf;
using anch::crypto::Hmac;
using anch::crypto::Kdf;
using anch::crypto::Mac;
using anch::crypto::SecretKey;
using anch::crypto::asBytes;
using anch::crypto::toHex;

#ifdef ANCH_TEST_EXPERIMENTAL
/*! Tested backend */
using Backend = anch::crypto::Experimental;
/*! Tested backend name */
constexpr std::string_view BACKEND = "experimental";
#else
/*! Tested backend */
using Backend = anch::crypto::OpenSSL;
/*! Tested backend name */
constexpr std::string_view BACKEND = "OpenSSL";
#endif


// Helpers +
/*!
 * Bytes of an hexadecimal text
 *
 * \param hex the hexadecimal text
 *
 * \return the bytes
 */
std::vector<std::byte>
fromHex(std::string_view hex) {
  std::vector<std::byte> bytes;
  for(std::size_t i = 0 ; i + 1 < hex.size() ; i += 2) {
    bytes.push_back(static_cast<std::byte>(std::stoul(std::string(hex.substr(i, 2)), nullptr, 16)));
  }
  return bytes;
}

/*!
 * Key of an hexadecimal text
 *
 * \param hex the hexadecimal text
 *
 * \return the key
 */
SecretKey
keyOf(std::string_view hex) {
  return SecretKey(fromHex(hex));
}

/*!
 * Check bytes against an hexadecimal text
 *
 * \param what the checked value
 * \param bytes the bytes
 * \param expected the expected hexadecimal text
 */
void
checkHex(std::string_view what, std::span<const std::byte> bytes, std::string_view expected) {
  std::string found = toHex(bytes);
  anch::ut::assertThat(found == expected, "{}: found {}, expected {}", what, found, expected);
}
// Helpers -


// Backends concepts +
/*! Backend which only computes digests */
struct DigestOnly {
  /*! Digest */
  template<typename A>
  using Digest = anch::crypto::OpenSSL::Digest<A>;
};

static_assert(anch::crypto::DigestBackend<anch::crypto::OpenSSL, anch::crypto::Sha256>);
static_assert(anch::crypto::MacBackend<anch::crypto::OpenSSL, Hmac<anch::crypto::Sha512>>);
static_assert(anch::crypto::AeadBackend<anch::crypto::OpenSSL, ChaCha20Poly1305>);
static_assert(anch::crypto::KdfBackend<anch::crypto::OpenSSL, Hkdf<anch::crypto::Sha256>>);
static_assert(anch::crypto::RandomBackend<anch::crypto::OpenSSL>);
static_assert(!anch::crypto::DigestBackend<anch::crypto::OpenSSL, Aes256Gcm>);
static_assert(!anch::crypto::AeadBackend<anch::crypto::OpenSSL, anch::crypto::Sha256>);
static_assert(anch::crypto::DigestBackend<DigestOnly, anch::crypto::Sha256>);
static_assert(!anch::crypto::AeadBackend<DigestOnly, Aes256Gcm>);
static_assert(!anch::crypto::RandomBackend<DigestOnly>);
#ifdef ANCH_TEST_EXPERIMENTAL
static_assert(anch::crypto::DigestBackend<anch::crypto::Experimental, anch::crypto::Sha512>);
static_assert(anch::crypto::MacBackend<anch::crypto::Experimental, Hmac<anch::crypto::Md5>>);
static_assert(anch::crypto::AeadBackend<anch::crypto::Experimental, Aes128Gcm>);
static_assert(anch::crypto::KdfBackend<anch::crypto::Experimental, Hkdf<anch::crypto::Sha1>>);
static_assert(anch::crypto::RandomBackend<anch::crypto::Experimental>);
static_assert(!anch::crypto::DigestBackend<anch::crypto::Experimental, anch::crypto::Sha3_256>);
static_assert(!anch::crypto::MacBackend<anch::crypto::Experimental, Hmac<anch::crypto::Sha3_512>>);
static_assert(!anch::crypto::AeadBackend<anch::crypto::Experimental, ChaCha20Poly1305>);
#endif
// Backends concepts -


// Digests +
/*!
 * Check the digests of "abc" and of the empty string
 *
 * \param name the algorithm name
 * \param abc the expected digest of "abc"
 * \param empty the expected digest of ""
 */
template<typename A>
void
checkDigest(std::string_view name, std::string_view abc, std::string_view empty) {
  if constexpr(anch::crypto::DigestBackend<Backend, A>) {
    checkHex(std::format("{}(abc)", name), Digest<A, Backend>::of("abc"), abc);
    checkHex(std::format("{}()", name), Digest<A, Backend>::of(""), empty);
  }
}

void
testDigestVectors() {
  checkDigest<anch::crypto::Md5>("MD5", "900150983cd24fb0d6963f7d28e17f72", "d41d8cd98f00b204e9800998ecf8427e");
  checkDigest<anch::crypto::Sha1>("SHA-1", "a9993e364706816aba3e25717850c26c9cd0d89d",
				  "da39a3ee5e6b4b0d3255bfef95601890afd80709");
  checkDigest<anch::crypto::Sha224>("SHA-224", "23097d223405d8228642a477bda255b32aadbce4bda0b3f7e36c9da7",
				    "d14a028c2a3a2bc9476102bb288234c415a2b01f828ea62ac5b3e42f");
  checkDigest<anch::crypto::Sha256>("SHA-256", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
				    "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  checkDigest<anch::crypto::Sha384>("SHA-384",
				    "cb00753f45a35e8bb5a03d699ac65007272c32ab0eded1631a8b605a43ff5bed"
				    "8086072ba1e7cc2358baeca134c825a7",
				    "38b060a751ac96384cd9327eb1b1e36a21fdb71114be07434c0cc7bf63f6e1da"
				    "274edebfe76f65fbd51ad2f14898b95b");
  checkDigest<anch::crypto::Sha512>("SHA-512",
				    "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a"
				    "2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f",
				    "cf83e1357eefb8bdf1542850d66d8007d620e4050b5715dc83f4a921d36ce9ce"
				    "47d0d13c5d85f2b0ff8318d2877eec2f63b931bd47417a81a538327af927da3e");
  checkDigest<anch::crypto::Sha3_256>("SHA3-256", "3a985da74fe225b2045c172d6bd390bd855f086e3e9d525b46bfe24511431532",
				      "a7ffc6f8bf1ed76651c14756a061d662f580ff4de43b49fa82d80a4b80f8434a");
  checkDigest<anch::crypto::Sha3_512>("SHA3-512",
				      "b751850b1a57168a5693cd924b6b096e08f621827444f70d884f5d0240d2712e"
				      "10e116e9192af3c91a7ec57647e3934057340b4cf408d5a56592f8274eec53f0",
				      "a69f73cca23a9ac5c8b567dc185a756e97c982164fe25859e0d1dcc1475c80a6"
				      "15b2123af1f5f94c11e3e9402c3ac558f500199d95b6d3e301758586281dcd26");
}

void
testDigestUpdate() {
  std::string data(100000, 'x');
  for(std::size_t i = 0 ; i < data.size() ; ++i) {
    data[i] = static_cast<char>('a' + i % 26);
  }
  auto expected = Digest<anch::crypto::Sha256, Backend>::of(data);
  // Chunks of every size from 1 to 1000 bytes
  Digest<anch::crypto::Sha256, Backend> digest;
  std::size_t offset = 0;
  for(std::size_t size = 1 ; offset < data.size() ; size = size % 1000 + 1) {
    std::size_t chunk = std::min(size, data.size() - offset);
    digest.update(std::string_view(data).substr(offset, chunk));
    offset += chunk;
  }
  anch::ut::assertThat(digest.finish() == expected, "chunks digest");
  // The object is reused after finish
  anch::ut::assertThat(digest.update(asBytes(data)).finish() == expected, "reused digest");
  checkHex("digest after finish", digest.finish(), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  // Stream (larger than the read buffer)
  std::istringstream input(data);
  anch::ut::assertThat(digest.update(input).finish() == expected, "stream digest");
  // Moved digest
  Digest<anch::crypto::Sha256, Backend> moved = std::move(digest);
  anch::ut::assertThat(moved.update(data).finish() == expected, "moved digest");
}
// Digests -


// MAC +
void
testHmacVectors() {
  // RFC 4231 test cases 1, 2, 6 and 7
  checkHex("HMAC-SHA256 1", Mac<Hmac<anch::crypto::Sha256>, Backend>::of(SecretKey(std::vector<std::byte>(20, std::byte{0x0b})), "Hi There"),
	   "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7");
  checkHex("HMAC-SHA256 2", Mac<Hmac<anch::crypto::Sha256>, Backend>::of(SecretKey(asBytes("Jefe")), "what do ya want for nothing?"),
	   "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
  SecretKey longKey(std::vector<std::byte>(131, std::byte{0xaa}));
  checkHex("HMAC-SHA256 6", Mac<Hmac<anch::crypto::Sha256>, Backend>::of(longKey, "Test Using Larger Than Block-Size Key - Hash Key First"),
	   "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54");
  checkHex("HMAC-SHA512 7", Mac<Hmac<anch::crypto::Sha512>, Backend>::of(longKey,
	   "This is a test using a larger than block-size key and a larger than block-size data."
	   " The key needs to be hashed before being used by the HMAC algorithm."),
	   "e37b6a775dc87dbaa4dfa9f96e5e3ffddebd71f8867289865df5a32d20cdc944"
	   "b6022cac3c4982b10d5eeb55c3e4de15134676fb6de0446065c97440fa8c6a58");
  // RFC 2202 test case 2
  checkHex("HMAC-SHA1 2", Mac<Hmac<anch::crypto::Sha1>, Backend>::of(SecretKey(asBytes("Jefe")), "what do ya want for nothing?"),
	   "effcdf6ae5eb2fa2d27416d5f184df9c259a7c79");
  // Empty key and message
  checkHex("HMAC-SHA256 empty", Mac<Hmac<anch::crypto::Sha256>, Backend>::of(SecretKey(std::size_t{0}), ""),
	   "b613679a0814d9ec772f95d778c35fc5ff1697c493715653c6c712144292c5ad");
}

void
testHmacReuse() {
  SecretKey key(asBytes("Jefe"));
  Mac<Hmac<anch::crypto::Sha256>, Backend> mac(key);
  auto first = mac.update("what do ya ").update("want for nothing?").finish();
  checkHex("first code", first, "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
  // Same key after finish
  anch::ut::assertThat(mac.update("what do ya want for nothing?").finish() == first, "code after finish");
  anch::ut::assertThat(mac.update("what do ya want for nothing?").verify(first), "verify");
  auto modified = first;
  modified[31] ^= std::byte{0x01};
  anch::ut::assertThat(!mac.update("what do ya want for nothing?").verify(modified), "verify modified code");
  anch::ut::assertThat(!mac.update("what do ya want for nothing?").verify(std::span(first).first(16)),
		       "verify truncated code");
  anch::ut::assertThat(!mac.update("what do ya want for nothing!").verify(first), "verify modified message");
}
// MAC -


// KDF +
void
testHkdfVectors() {
  // RFC 5869 test case 1
  SecretKey ikm(std::vector<std::byte>(22, std::byte{0x0b}));
  SecretKey okm = Kdf<Hkdf<anch::crypto::Sha256>, Backend>::derive(ikm, 42, fromHex("000102030405060708090a0b0c"),
							  fromHex("f0f1f2f3f4f5f6f7f8f9"));
  checkHex("HKDF 1", okm.bytes(),
	   "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865");
  // RFC 5869 test case 3: no salt, no info
  okm = Kdf<Hkdf<anch::crypto::Sha256>, Backend>::derive(ikm, 42);
  checkHex("HKDF 3", okm.bytes(),
	   "8da4e775a563c18f715f802a063c5a31b8a11f5c5ee1879ec3454e5f3c738d2d9d201395faa4b61a96c8");
  // At most 255 blocks
  anch::ut::assertThat(Kdf<Hkdf<anch::crypto::Sha256>, Backend>::derive(ikm, 255 * 32).size() == 255 * 32, "HKDF max size");
  bool error = false;
  try {
    Kdf<Hkdf<anch::crypto::Sha256>, Backend>::derive(ikm, 255 * 32 + 1);
  } catch(const CryptoError&) {
    error = true;
  }
  anch::ut::assertThat(error, "HKDF size too large");
}
// KDF -


// AEAD +
/*!
 * Check an AEAD test vector, then open it
 *
 * \param name the vector name
 * \param key the key
 * \param nonce the nonce
 * \param aad the associated data
 * \param plaintext the message
 * \param expected the expected ciphertext and tag
 */
template<typename A>
void
checkAead(std::string_view name, std::string_view key, std::string_view nonce, std::span<const std::byte> aad,
	  std::span<const std::byte> plaintext, std::string_view expected) {
  if constexpr(anch::crypto::AeadBackend<Backend, A>) {
    Aead<A, Backend> aead(keyOf(key));
    typename Aead<A, Backend>::Nonce n;
    std::ranges::copy(fromHex(nonce), n.begin());
    auto sealed = aead.sealWithNonce(n, plaintext, aad);
    checkHex(name, sealed, expected);
    auto opened = aead.openWithNonce(n, sealed, aad);
    anch::ut::assertThat(opened.has_value() && std::ranges::equal(*opened, plaintext), "{}: open", name);
  }
}

void
testAeadVectors() {
  // GCM specification (McGrew and Viega) test cases 2, 4 and 16
  checkAead<Aes128Gcm>("AES-128-GCM 2", "00000000000000000000000000000000", "000000000000000000000000", {},
		       fromHex("00000000000000000000000000000000"),
		       "0388dace60b6a392f328c2b971b2fe78ab6e47d42cec13bdf53a67b21257bddf");
  std::vector<std::byte> aad = fromHex("feedfacedeadbeeffeedfacedeadbeefabaddad2");
  std::vector<std::byte> plaintext = fromHex("d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a72"
					     "1c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b39");
  checkAead<Aes128Gcm>("AES-128-GCM 4", "feffe9928665731c6d6a8f9467308308", "cafebabefacedbaddecaf888", aad, plaintext,
		       "42831ec2217774244b7221b784d0d49ce3aa212f2c02a4e035c17e2329aca12e"
		       "21d514b25466931c7d8f6a5aac84aa051ba30b396a0aac973d58e091"
		       "5bc94fbc3221a5db94fae95ae7121a47");
  checkAead<Aes256Gcm>("AES-256-GCM 16", "feffe9928665731c6d6a8f9467308308feffe9928665731c6d6a8f9467308308",
		       "cafebabefacedbaddecaf888", aad, plaintext,
		       "522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa"
		       "8cb08e48590dbb3da7b08b1056828838c5f61e6393ba7a0abcc9f662"
		       "76fc6ece0f4e1768cddf8853bb2d551b");
  // RFC 8439 section 2.8.2
  checkAead<ChaCha20Poly1305>("ChaCha20-Poly1305", "808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9f",
			      "070000004041424344454647", fromHex("50515253c0c1c2c3c4c5c6c7"),
			      asBytes("Ladies and Gentlemen of the class of '99: If I could offer you only one tip for"
				      " the future, sunscreen would be it."),
			      "d31a8d34648e60db7b86afbc53ef7ec2a4aded51296e08fea9e2b5a736ee62d6"
			      "3dbea45e8ca9671282fafb69da92728b1a71de0a9e060b2905d6a5b67ecd3b36"
			      "92ddbd7f2d778b8c9803aee328091b58fab324e4fad675945585808b4831d7bc"
			      "3ff4def08e4b7a9de576d26586cec64b6116"
			      "1ae10b594f09e26a7e902ecbd0600691");
}

/*!
 * Seal and open messages of several sizes, check that each message is refused when modified
 *
 * \param name the algorithm name
 */
template<typename A>
void
checkRoundTrip(std::string_view name) {
  if constexpr(anch::crypto::AeadBackend<Backend, A>) {
    SecretKey key = SecretKey::generate<Backend>(A::keySize);
    Aead<A, Backend> aead(key);
    std::vector<std::byte> aad = fromHex("0102030405");
    for(std::size_t size : {0uz, 1uz, 15uz, 16uz, 17uz, 1000uz}) {
      std::vector<std::byte> message(size);
      anch::crypto::randomBytes<Backend>(message);
      auto sealed = aead.seal(message, aad);
      anch::ut::assertThat(sealed.size() == size + Aead<A, Backend>::OVERHEAD, "{} {}: sealed size", name, size);
      anch::ut::assertThat(aead.seal(message, aad) != sealed, "{} {}: same nonce twice", name, size);
      auto opened = aead.open(sealed, aad);
      anch::ut::assertThat(opened.has_value() && *opened == message, "{} {}: open", name, size);
      // Every modified byte (nonce, ciphertext, tag) is detected
      for(std::size_t i = 0 ; i < sealed.size() ; ++i) {
        auto modified = sealed;
        modified[i] ^= std::byte{0x80};
        auto refused = aead.open(modified, aad);
        anch::ut::assertThat(!refused.has_value() && refused.error() == AeadError::AUTHENTICATION,
  			   "{} {}: byte {} modified", name, size, i);
      }
      anch::ut::assertThat(aead.open(sealed, fromHex("0102030406")).error() == AeadError::AUTHENTICATION,
  			 "{} {}: other associated data", name, size);
      anch::ut::assertThat(aead.open(sealed).error() == AeadError::AUTHENTICATION,
  			 "{} {}: no associated data", name, size);
      anch::ut::assertThat(aead.open(std::span(sealed).first(Aead<A, Backend>::OVERHEAD - 1), aad).error() == AeadError::TRUNCATED,
  			 "{} {}: truncated", name, size);
      Aead<A, Backend> other(SecretKey::generate<Backend>(A::keySize));
      anch::ut::assertThat(other.open(sealed, aad).error() == AeadError::AUTHENTICATION, "{} {}: other key", name, size);
    }
  }
}

void
testAeadRoundTrip() {
  checkRoundTrip<Aes128Gcm>("AES-128-GCM");
  checkRoundTrip<Aes256Gcm>("AES-256-GCM");
  checkRoundTrip<ChaCha20Poly1305>("ChaCha20-Poly1305");
}

/*!
 * Seal messages with an object, compare with new objects (the key is kept between messages)
 *
 * \param name the algorithm name
 */
template<typename A>
void
checkReuse(std::string_view name) {
  if constexpr(anch::crypto::AeadBackend<Backend, A>) {
    SecretKey key = SecretKey::generate<Backend>(A::keySize);
    Aead<A, Backend> aead(key);
    for(int i = 0 ; i < 3 ; ++i) {
      typename Aead<A, Backend>::Nonce nonce;
      anch::crypto::randomBytes<Backend>(nonce);
      std::string message = std::format("message {}", i);
      auto sealed = aead.sealWithNonce(nonce, asBytes(message));
      anch::ut::assertThat(Aead<A, Backend>(key).sealWithNonce(nonce, asBytes(message)) == sealed, "{}: message {}", name, i);
      anch::ut::assertThat(aead.openWithNonce(nonce, sealed).has_value(), "{}: open message {}", name, i);
      // An authentication failure does not change the next messages
      auto modified = sealed;
      modified[0] ^= std::byte{0x01};
      anch::ut::assertThat(!aead.openWithNonce(nonce, modified).has_value(), "{}: modified message {}", name, i);
    }
  }
}

void
testAeadReuse() {
  checkReuse<Aes128Gcm>("AES-128-GCM");
  checkReuse<Aes256Gcm>("AES-256-GCM");
  checkReuse<ChaCha20Poly1305>("ChaCha20-Poly1305");
}

void
testAeadKeySize() {
  bool error = false;
  try {
    Aead<Aes256Gcm, Backend> aead(SecretKey::generate<Backend>(16));
  } catch(const std::invalid_argument&) {
    error = true;
  }
  anch::ut::assertThat(error, "AES-256-GCM with a 16 bytes key");
}
// AEAD -


// Keys and bytes +
void
testRandom() {
  std::array<std::byte, 32> first{};
  std::array<std::byte, 32> second{};
  anch::crypto::randomBytes<Backend>(first);
  anch::crypto::randomBytes<Backend>(second);
  anch::ut::assertThat(first != second, "random bytes are different");
  anch::crypto::randomBytes<Backend>(std::span<std::byte>());
}

void
testSecretKey() {
  SecretKey key = SecretKey::generate<Backend>(32);
  anch::ut::assertThat(key.size() == 32, "generated key size");
  SecretKey copy(key.bytes());
  anch::ut::assertThat(copy == key, "same bytes");
  SecretKey moved(std::move(copy));
  anch::ut::assertThat(moved == key && copy.size() == 0 && copy.bytes().empty(), "moved key");
  SecretKey other = SecretKey::generate<Backend>(32);
  anch::ut::assertThat(!(other == key), "different keys");
  other = std::move(moved);
  anch::ut::assertThat(other == key && moved.size() == 0, "move assigned key");
  anch::ut::assertThat(!(SecretKey(std::size_t{31}) == SecretKey(std::size_t{32})), "different sizes");
}

void
testBytes() {
  checkHex("toHex", fromHex("00017f80ff"), "00017f80ff");
  checkHex("asBytes", asBytes("ab"), "6162");
  anch::ut::assertThat(anch::crypto::constantTimeEquals(asBytes("abc"), asBytes("abc")), "same bytes");
  anch::ut::assertThat(!anch::crypto::constantTimeEquals(asBytes("abc"), asBytes("abd")), "different bytes");
  anch::ut::assertThat(!anch::crypto::constantTimeEquals(asBytes("abc"), asBytes("ab")), "different sizes");
  anch::ut::assertThat(anch::crypto::constantTimeEquals({}, {}), "empty bytes");
  std::vector<std::byte> secret = fromHex("0102030405");
  anch::crypto::secureErase(secret);
  checkHex("secureErase", secret, "0000000000");
}
// Keys and bytes -


void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name(std::format("AnCH crypto API unit tests ({} backend)", BACKEND))
    .description(std::format("Test AnCH crypto API with the {} backend (algorithms which it does not provide are"
			     " skipped)", BACKEND))
    .add("digest-vectors", testDigestVectors)
    .add("digest-update", testDigestUpdate)
    .add("hmac-vectors", testHmacVectors)
    .add("hmac-reuse", testHmacReuse)
    .add("hkdf-vectors", testHkdfVectors)
    .add("aead-vectors", testAeadVectors)
    .add("aead-round-trip", testAeadRoundTrip)
    .add("aead-reuse", testAeadReuse)
    .add("aead-key-size", testAeadKeySize)
    .add("random", testRandom)
    .add("secret-key", testSecretKey)
    .add("bytes", testBytes)
    ;
}

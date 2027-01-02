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
#include "crypto/keyWrap.hpp"
#include "crypto/bytes.hpp"
#include "crypto/error.hpp"
#include "crypto/secretKey.hpp"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::crypto::Aes128Kw;
using anch::crypto::Aes192Kw;
using anch::crypto::Aes256Kw;
using anch::crypto::Aes128Kwp;
using anch::crypto::Aes192Kwp;
using anch::crypto::Aes256Kwp;
using anch::crypto::KeyWrap;
using anch::crypto::KeyWrapError;
using anch::crypto::SecretKey;
using anch::crypto::toHex;

// Algorithms of the backend: a cipher of messages is not a key wrap, and conversely
static_assert(anch::crypto::KeyWrapBackend<anch::crypto::OpenSSL, Aes256Kw>);
static_assert(anch::crypto::KeyWrapBackend<anch::crypto::OpenSSL, Aes256Kwp>);
static_assert(!anch::crypto::KeyWrapBackend<anch::crypto::OpenSSL, anch::crypto::Aes256Gcm>);
static_assert(!anch::crypto::AeadBackend<anch::crypto::OpenSSL, Aes256Kw>);

namespace {

  /*!
   * Key of an hexadecimal text
   *
   * \param hex the hexadecimal text
   *
   * \return the key
   */
  SecretKey
  keyOf(std::string_view hex) {
    SecretKey key(hex.size() / 2);
    for(std::size_t i = 0 ; i < key.size() ; ++i) {
      key.bytes()[i] = static_cast<std::byte>(std::stoul(std::string(hex.substr(2 * i, 2)), nullptr, 16));
    }
    return key;
  }

  /*!
   * Wrap a key and compare it with the expected value, then unwrap it
   *
   * \tparam A the algorithm
   *
   * \param name the vector name
   * \param wrappingKey the wrapping key
   * \param key the key to wrap
   * \param expected the expected wrapped key
   */
  template<typename A>
  void
  checkVector(std::string_view name, std::string_view wrappingKey, std::string_view key, std::string_view expected) {
    KeyWrap<A> wrapper(keyOf(wrappingKey));
    const std::vector<std::byte> wrapped = wrapper.wrap(keyOf(key));
    anch::ut::assertThat(toHex(wrapped) == expected, "{}: {} instead of {}", name, toHex(wrapped), expected);
    const auto unwrapped = wrapper.unwrap(wrapped);
    anch::ut::assertThat(unwrapped.has_value() && *unwrapped == keyOf(key), "{}: unwrapped key", name);
  }

  /*!
   * Wrap and unwrap keys of every accepted size, and refuse what has been modified
   *
   * \tparam A the algorithm
   *
   * \param name the algorithm name
   * \param sizes the sizes
   */
  template<typename A>
  void
  checkSizes(std::string_view name, const std::vector<std::size_t>& sizes) {
    KeyWrap<A> wrapper(SecretKey::generate(A::keySize));
    KeyWrap<A> other(SecretKey::generate(A::keySize));
    for(const std::size_t size : sizes) {
      const SecretKey key = SecretKey::generate(size);
      const std::vector<std::byte> wrapped = wrapper.wrap(key);
      anch::ut::assertThat(wrapped.size() == (size + 7) / 8 * 8 + 8,
			   "{} {}: wrapped size {}", name, size, wrapped.size());
      anch::ut::assertThat(wrapper.wrap(key) == wrapped, "{} {}: not deterministic", name, size);
      const auto refused = other.unwrap(wrapped);
      anch::ut::assertThat(!refused.has_value() && refused.error() == KeyWrapError::INTEGRITY,
			   "{} {}: other key", name, size);
      for(std::size_t i = 0 ; i < wrapped.size() ; ++i) {
	std::vector<std::byte> modified = wrapped;
	modified[i] ^= std::byte{1};
	const auto result = wrapper.unwrap(modified);
	anch::ut::assertThat(!result.has_value() && result.error() == KeyWrapError::INTEGRITY,
			     "{} {}: byte {}", name, size, i);
      }
      // The object is still usable after the refused values
      const auto unwrapped = wrapper.unwrap(wrapped);
      anch::ut::assertThat(unwrapped.has_value() && *unwrapped == key, "{} {}: unwrapped key", name, size);
    }
  }

  /*!
   * Check that a key is not wrapped because of its size
   *
   * \tparam A the algorithm
   *
   * \param size the size
   */
  template<typename A>
  void
  checkRefused(std::size_t size) {
    KeyWrap<A> wrapper(SecretKey::generate(A::keySize));
    try {
      wrapper.wrap(SecretKey(size));
    } catch(const std::invalid_argument&) {
      return;
    }
    anch::ut::fail("Key of " + std::to_string(size) + " bytes should not be wrapped");
  }

  /*! Vectors of RFC 3394 (section 4) */
  void
  testRfc3394() {
    const std::string_view kek = "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f";
    const std::string_view key = "00112233445566778899aabbccddeeff000102030405060708090a0b0c0d0e0f";
    checkVector<Aes128Kw>("4.1", kek.substr(0, 32), key.substr(0, 32),
			  "1fa68b0a8112b447aef34bd8fb5a7b829d3e862371d2cfe5");
    checkVector<Aes192Kw>("4.2", kek.substr(0, 48), key.substr(0, 32),
			  "96778b25ae6ca435f92b5b97c050aed2468ab8a17ad84e5d");
    checkVector<Aes256Kw>("4.3", kek, key.substr(0, 32),
			  "64e8c3f9ce0f5ba263e9777905818a2a93c8191e7d6e8ae7");
    checkVector<Aes192Kw>("4.4", kek.substr(0, 48), key.substr(0, 48),
			  "031d33264e15d33268f24ec260743edce1c6c7ddee725a936ba814915c6762d2");
    checkVector<Aes256Kw>("4.5", kek, key.substr(0, 48),
			  "a8f9bc1612c68b3ff6e6f4fbe30e71e4769c8b80a32cb8958cd5d17d6b254da1");
    checkVector<Aes256Kw>("4.6", kek, key,
			  "28c9f404c4b810f4cbccb35cfb87f8263f5786e2d80ed326cbc7f0e71a99f43bfb988b9b7a02dd21");
  }

  /*! Vectors of RFC 5649 (section 6) */
  void
  testRfc5649() {
    const std::string_view kek = "5840df6e29b02af1ab493b705bf16ea1ae8338f4dcc176a8";
    checkVector<Aes192Kwp>("20 octets", kek, "c37b7e6492584340bed12207808941155068f738",
			   "138bdeaa9b8fa7fc61f97742e72248ee5ae6ae5360d1ae6a5f54f373fa543b6a");
    checkVector<Aes192Kwp>("7 octets", kek, "466f7250617369", "afbeb0f07dfbf5419200f2ccb50bb24f");
  }

  /*! Keys of every size, modified values and other keys */
  void
  testRoundTrip() {
    checkSizes<Aes128Kw>("AES-128-KW", {16, 24, 32, 64, 2048});
    checkSizes<Aes192Kw>("AES-192-KW", {16, 24, 32});
    checkSizes<Aes256Kw>("AES-256-KW", {16, 24, 32});
    checkSizes<Aes128Kwp>("AES-128-KWP", {1, 7, 8, 9, 15, 16, 17, 32, 33, 1190});
    checkSizes<Aes192Kwp>("AES-192-KWP", {1, 8, 9, 32});
    checkSizes<Aes256Kwp>("AES-256-KWP", {1, 8, 9, 32});
  }

  /*! Sizes which are refused */
  void
  testSizes() {
    for(const std::size_t size : std::vector<std::size_t>{0, 1, 8, 15, 17, 20, 31}) {
      checkRefused<Aes256Kw>(size);
    }
    checkRefused<Aes256Kwp>(0);
    KeyWrap<Aes256Kw> kw(SecretKey::generate(32));
    KeyWrap<Aes256Kwp> kwp(SecretKey::generate(32));
    const std::vector<std::byte> bytes(64);
    for(const std::size_t size : std::vector<std::size_t>{0, 1, 7, 8, 16, 23, 25, 39}) {
      const auto result = kw.unwrap(std::span(bytes).first(size));
      anch::ut::assertThat(!result.has_value() && result.error() == KeyWrapError::SIZE, "KW: {} bytes", size);
    }
    for(const std::size_t size : std::vector<std::size_t>{0, 1, 7, 8, 15, 17, 23}) {
      const auto result = kwp.unwrap(std::span(bytes).first(size));
      anch::ut::assertThat(!result.has_value() && result.error() == KeyWrapError::SIZE, "KWP: {} bytes", size);
    }
    for(const std::size_t size : std::vector<std::size_t>{0, 16, 24, 31, 33}) {
      bool refused = false;
      try {
	KeyWrap<Aes256Kw> wrapper{SecretKey(size)};
      } catch(const std::invalid_argument&) {
	refused = true;
      }
      anch::ut::assertThat(refused, "Wrapping key of {} bytes should be refused", size);
    }
  }

  /*! KW and KWP are not compatible */
  void
  testIncompatible() {
    const SecretKey wrappingKey = SecretKey::generate(32);
    KeyWrap<Aes256Kw> kw(wrappingKey);
    KeyWrap<Aes256Kwp> kwp(wrappingKey);
    const SecretKey key = SecretKey::generate(32);
    const auto fromKw = kwp.unwrap(kw.wrap(key));
    anch::ut::assertThat(!fromKw.has_value() && fromKw.error() == KeyWrapError::INTEGRITY, "KW read as KWP");
    const auto fromKwp = kw.unwrap(kwp.wrap(key));
    anch::ut::assertThat(!fromKwp.has_value() && fromKwp.error() == KeyWrapError::INTEGRITY, "KWP read as KW");
  }

  /*!
   * Unwrap with the backend in a buffer followed by other bytes, which have to be left unchanged
   *
   * \tparam A the algorithm
   *
   * \param name the algorithm name
   */
  template<typename A>
  void
  checkBounds(std::string_view name) {
    constexpr std::size_t GUARD = 64;
    constexpr std::byte MARK{0xA5};
    const SecretKey wrappingKey = SecretKey::generate(A::keySize);
    const SecretKey key = SecretKey::generate(16);
    std::vector<std::byte> wrapped = KeyWrap<A>(wrappingKey).wrap(key);
    anch::crypto::OpenSSL::KeyWrap<A> impl(wrappingKey.bytes());
    for(const bool valid : {true, false}) {
      if(!valid) {
	wrapped.back() ^= std::byte{1};
      }
      std::vector<std::byte> buffer(wrapped.size() + GUARD, MARK);
      const auto size = impl.unwrap(wrapped, std::span(buffer).first(wrapped.size()));
      anch::ut::assertThat(size.has_value() == valid, "{}: unwrapped {} instead of {}", name, size.has_value(), valid);
      anch::ut::assertThat(std::ranges::all_of(std::span(buffer).last(GUARD), [](std::byte b) { return b == MARK; }),
			   "{}: written after the buffer (valid: {})", name, valid);
    }
    // A buffer which has only the size of the key is refused
    std::vector<std::byte> small(wrapped.size() - 8);
    bool refused = false;
    try {
      impl.unwrap(wrapped, small);
    } catch(const anch::crypto::CryptoError&) {
      refused = true;
    }
    anch::ut::assertThat(refused, "{}: buffer too small", name);
  }

  /*! Nothing is written outside of the buffers */
  void
  testBounds() {
    checkBounds<Aes256Kw>("KW");
    checkBounds<Aes256Kwp>("KWP");
  }

  /*! Moved objects */
  void
  testMove() {
    const SecretKey key = SecretKey::generate(32);
    KeyWrap<Aes256Kw> first(SecretKey::generate(32));
    const std::vector<std::byte> wrapped = first.wrap(key);
    KeyWrap<Aes256Kw> second(std::move(first));
    anch::ut::assertTrue(second.unwrap(wrapped).has_value(), "Move constructor");
    KeyWrap<Aes256Kw> third(SecretKey::generate(32));
    third = std::move(second);
    anch::ut::assertTrue(third.unwrap(wrapped).has_value(), "Move assignment");
  }

}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("anch-crypto-key-wrap")
    .description("AES key wrap (RFC 3394) and AES key wrap with padding (RFC 5649)")
    .add("rfc3394", testRfc3394)
    .add("rfc5649", testRfc5649)
    .add("round-trip", testRoundTrip)
    .add("sizes", testSizes)
    .add("incompatible", testIncompatible)
    .add("bounds", testBounds)
    .add("move", testMove);
}

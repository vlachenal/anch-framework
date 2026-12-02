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
#pragma once

#include <algorithm>
#include <cstring>
#include <format>
#include <limits>
#include <stdexcept>

#include "crypto/bytes.hpp"
#include "crypto/error.hpp"

namespace anch::crypto::experimental {

  // Digests +
  template<typename H>
  HashDigest<H>::HashDigest(): _hash() {
    hash().reset();
  }

  template<typename H>
  anch::crypto::experimental::Hash<H::getOutputSize(), H::getBlockSize()>&
  HashDigest<H>::hash() {
    return _hash;
  }

  template<typename H>
  void
  HashDigest<H>::update(std::span<const std::byte> data) {
    if(!data.empty()) {
      hash().addData(reinterpret_cast<const uint8_t*>(data.data()), data.size());
    }
  }

  template<typename H>
  void
  HashDigest<H>::finish(std::span<std::byte> output) {
    if(output.size() != H::getOutputSize()) {
      throw anch::crypto::CryptoError("digest output size");
    }
    hash().finalize();
    const auto& digest = _hash.digest();
    std::memcpy(output.data(), digest.data(), digest.size());
    hash().reset();
  }
  // Digests -

  // HMAC +
  template<typename A>
  requires anch::crypto::HmacAlgorithm<A> && Implemented<typename A::Hash>
  HmacOf<A>::HmacOf(std::span<const std::byte> key): _innerPad(), _outerPad(), _inner() {
    std::array<std::byte, H::blockSize> block{};
    if(key.size() > H::blockSize) { // Long keys are replaced by their digest
      DigestOf<H> digest;
      digest.update(key);
      digest.finish(std::span(block).first(H::size));
    } else {
      std::ranges::copy(key, block.begin());
    }
    for(std::size_t i = 0 ; i < H::blockSize ; ++i) {
      _innerPad[i] = block[i] ^ std::byte{0x36};
      _outerPad[i] = block[i] ^ std::byte{0x5c};
    }
    anch::crypto::secureErase(block);
    _inner.update(_innerPad);
  }

  template<typename A>
  requires anch::crypto::HmacAlgorithm<A> && Implemented<typename A::Hash>
  HmacOf<A>::~HmacOf() noexcept {
    anch::crypto::secureErase(_innerPad);
    anch::crypto::secureErase(_outerPad);
  }

  template<typename A>
  requires anch::crypto::HmacAlgorithm<A> && Implemented<typename A::Hash>
  void
  HmacOf<A>::update(std::span<const std::byte> data) {
    _inner.update(data);
  }

  template<typename A>
  requires anch::crypto::HmacAlgorithm<A> && Implemented<typename A::Hash>
  void
  HmacOf<A>::finish(std::span<std::byte> output) {
    std::array<std::byte, H::size> inner;
    _inner.finish(inner);
    DigestOf<H> outer;
    outer.update(_outerPad);
    outer.update(inner);
    outer.finish(output);
    _inner.update(_innerPad); // Next code with the same key
  }
  // HMAC -

  // HKDF +
  template<typename A>
  requires anch::crypto::HkdfAlgorithm<A> && Implemented<typename A::Hash>
  void
  HkdfOf<A>::derive(std::span<const std::byte> key,
		    std::span<const std::byte> salt,
		    std::span<const std::byte> info,
		    std::span<std::byte> output) {
    using H = typename A::Hash;
    if(output.size() > 255 * H::size) {
      throw anch::crypto::CryptoError(std::format("HKDF of {} bytes (at most {})", output.size(), 255 * H::size));
    }
    // Extract: pseudorandom key (without salt: zeros)
    std::array<std::byte, H::size> prk;
    {
      const std::array<std::byte, H::size> zeros{};
      HmacOf<anch::crypto::Hmac<H>> extract(salt.empty() ? std::span<const std::byte>(zeros) : salt);
      extract.update(key);
      extract.finish(prk);
    }
    // Expand: T(i) = HMAC(PRK, T(i-1) | info | i)
    HmacOf<anch::crypto::Hmac<H>> expand(prk);
    std::array<std::byte, H::size> block;
    std::size_t blockSize = 0;
    std::byte counter{0};
    for(std::size_t offset = 0 ; offset < output.size() ; offset += H::size) {
      counter = static_cast<std::byte>(std::to_integer<unsigned int>(counter) + 1);
      expand.update(std::span(block).first(blockSize));
      expand.update(info);
      expand.update(std::span(&counter, 1));
      expand.finish(block);
      blockSize = H::size;
      std::size_t size = std::min(H::size, output.size() - offset);
      std::ranges::copy(std::span(block).first(size), output.begin() + static_cast<std::ptrdiff_t>(offset));
    }
    anch::crypto::secureErase(prk);
    anch::crypto::secureErase(block);
  }
  // HKDF -

  // GCM +
  template<typename A>
  requires Implemented<A> && anch::crypto::AeadAlgorithm<A>
  GcmOf<A>::GcmOf(std::span<const std::byte> key): _cipher(makeCipher(key)), _hashKey() {
    Block zero{};
    Block hashKey;
    _cipher.cipher(zero, hashKey);
    std::memcpy(_hashKey.data(), hashKey.data(), hashKey.size());
    anch::crypto::secureErase(std::as_writable_bytes(std::span(hashKey)));
  }

  template<typename A>
  requires Implemented<A> && anch::crypto::AeadAlgorithm<A>
  GcmOf<A>::~GcmOf() noexcept {
    anch::crypto::secureErase(_hashKey);
  }

  template<typename A>
  requires Implemented<A> && anch::crypto::AeadAlgorithm<A>
  typename GcmOf<A>::Cipher
  GcmOf<A>::makeCipher(std::span<const std::byte> key) {
    if(key.size() != A::keySize) {
      throw std::invalid_argument(std::format("GCM key of {} bytes instead of {}", key.size(), A::keySize));
    }
    std::array<uint8_t, A::keySize> bytes;
    std::memcpy(bytes.data(), key.data(), key.size());
    Cipher cipher(bytes.data());
    anch::crypto::secureErase(std::as_writable_bytes(std::span(bytes)));
    return cipher;
  }

  template<typename A>
  requires Implemented<A> && anch::crypto::AeadAlgorithm<A>
  typename GcmOf<A>::Block
  GcmOf<A>::counterBlock(std::span<const std::byte> nonce, std::size_t size, std::size_t tag) {
    if(nonce.size() != 12) {
      throw std::invalid_argument(std::format("GCM nonce of {} bytes instead of 12", nonce.size()));
    }
    if(tag != 16) {
      throw std::invalid_argument(std::format("GCM tag of {} bytes instead of 16", tag));
    }
    // At most 2^32 - 2 blocks: the counter is 32 bits long
    if(size / 16 > std::numeric_limits<uint32_t>::max() - 2) {
      throw std::invalid_argument(std::format("GCM message of {} bytes", size));
    }
    Block counter{};
    std::memcpy(counter.data(), nonce.data(), nonce.size());
    counter[15] = 1;
    return counter;
  }

  template<typename A>
  requires Implemented<A> && anch::crypto::AeadAlgorithm<A>
  void
  GcmOf<A>::counterMode(Block counter, std::span<const std::byte> input, std::span<std::byte> output) {
    Block keyStream;
    for(std::size_t offset = 0 ; offset < input.size() ; offset += 16) {
      // inc32: the last 32 bits are incremented (big endian, modulo 2^32)
      for(std::size_t i = 15 ; i >= 12 ; --i) {
	if(++counter[i] != 0) {
	  break;
	}
      }
      _cipher.cipher(counter, keyStream);
      std::size_t size = std::min(std::size_t{16}, input.size() - offset);
      for(std::size_t i = 0 ; i < size ; ++i) {
	output[offset + i] = input[offset + i] ^ static_cast<std::byte>(keyStream[i]);
      }
    }
    anch::crypto::secureErase(std::as_writable_bytes(std::span(keyStream)));
  }

  template<typename A>
  requires Implemented<A> && anch::crypto::AeadAlgorithm<A>
  void
  GcmOf<A>::computeTag(const Block& counter,
		       std::span<const std::byte> aad,
		       std::span<const std::byte> ciphertext,
		       std::span<std::byte, 16> tag) {
    std::array<std::byte, 16> hash;
    anch::crypto::experimental::ghash(_hashKey, aad, ciphertext, hash);
    Block mask;
    _cipher.cipher(counter, mask);
    for(std::size_t i = 0 ; i < 16 ; ++i) {
      tag[i] = hash[i] ^ static_cast<std::byte>(mask[i]);
    }
  }

  template<typename A>
  requires Implemented<A> && anch::crypto::AeadAlgorithm<A>
  void
  GcmOf<A>::seal(std::span<const std::byte> nonce,
		 std::span<const std::byte> aad,
		 std::span<const std::byte> plaintext,
		 std::span<std::byte> ciphertext,
		 std::span<std::byte> tag) {
    Block counter = counterBlock(nonce, plaintext.size(), tag.size());
    counterMode(counter, plaintext, ciphertext);
    computeTag(counter, aad, ciphertext, tag.template first<16>());
  }

  template<typename A>
  requires Implemented<A> && anch::crypto::AeadAlgorithm<A>
  bool
  GcmOf<A>::open(std::span<const std::byte> nonce,
		 std::span<const std::byte> aad,
		 std::span<const std::byte> ciphertext,
		 std::span<const std::byte> tag,
		 std::span<std::byte> plaintext) {
    Block counter = counterBlock(nonce, ciphertext.size(), tag.size());
    std::array<std::byte, 16> expected;
    computeTag(counter, aad, ciphertext, expected);
    if(!anch::crypto::constantTimeEquals(expected, tag)) {
      return false; // Nothing is decrypted
    }
    counterMode(counter, ciphertext, plaintext);
    return true;
  }
  // GCM -

}  // anch::crypto::experimental

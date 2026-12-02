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
#include "crypto/experimental.hpp"
#include "crypto/error.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <string>

#include <unistd.h>

namespace {

  /*! GF(2^128) element: bits 0 to 63 in high, 64 to 127 in low (GCM bit order: bit 0 is the most significant) */
  struct Element {
    /*! Bits 0 to 63 */
    uint64_t high;
    /*! Bits 64 to 127 */
    uint64_t low;
  };

  /*!
   * Element of 16 bytes (big endian)
   *
   * \param bytes the bytes
   *
   * \return the element
   */
  Element
  load(std::span<const std::byte, 16> bytes) {
    Element element{0, 0};
    for(std::size_t i = 0 ; i < 8 ; ++i) {
      element.high = (element.high << 8) | std::to_integer<uint64_t>(bytes[i]);
      element.low = (element.low << 8) | std::to_integer<uint64_t>(bytes[i + 8]);
    }
    return element;
  }

  /*!
   * Multiplication in GF(2^128) modulo x^128 + x^7 + x^2 + x + 1 (NIST SP 800-38D, algorithm 1) without branch
   *
   * \param x the first element
   * \param y the second element
   *
   * \return the product
   */
  Element
  multiply(const Element& x, const Element& y) {
    Element z{0, 0};
    Element v = y;
    for(unsigned int i = 0 ; i < 128 ; ++i) {
      uint64_t bit = (i < 64) ? (x.high >> (63 - i)) & 1 : (x.low >> (127 - i)) & 1;
      uint64_t mask = uint64_t{0} - bit;
      z.high ^= v.high & mask;
      z.low ^= v.low & mask;
      // v = v * x: shift right, reduced by R = 11100001 || 0^120 when the last bit is set
      uint64_t reduce = uint64_t{0} - (v.low & 1);
      v.low = (v.low >> 1) | (v.high << 63);
      v.high = (v.high >> 1) ^ (0xe100000000000000 & reduce);
    }
    return z;
  }

  /*!
   * Add data (zero padded to blocks) to the hash
   *
   * \param hash the hash
   * \param key the hash subkey
   * \param data the data
   */
  void
  absorb(Element& hash, const Element& key, std::span<const std::byte> data) {
    for(std::size_t offset = 0 ; offset < data.size() ; offset += 16) {
      std::array<std::byte, 16> block{};
      std::ranges::copy(data.subspan(offset, std::min(std::size_t{16}, data.size() - offset)), block.begin());
      Element element = load(block);
      hash.high ^= element.high;
      hash.low ^= element.low;
      hash = multiply(hash, key);
    }
  }

}


void
anch::crypto::experimental::ghash(std::span<const std::byte, 16> hashKey,
				  std::span<const std::byte> aad,
				  std::span<const std::byte> ciphertext,
				  std::span<std::byte, 16> output) {
  Element key = load(hashKey);
  Element hash{0, 0};
  absorb(hash, key, aad);
  absorb(hash, key, ciphertext);
  // Sizes in bits
  hash.high ^= static_cast<uint64_t>(aad.size()) * 8;
  hash.low ^= static_cast<uint64_t>(ciphertext.size()) * 8;
  hash = multiply(hash, key);
  for(std::size_t i = 0 ; i < 8 ; ++i) {
    output[i] = static_cast<std::byte>(hash.high >> (56 - 8 * i));
    output[i + 8] = static_cast<std::byte>(hash.low >> (56 - 8 * i));
  }
}

void
anch::crypto::experimental::randomBytes(std::span<std::byte> output) {
  // getentropy gives at most 256 bytes per call
  for(std::size_t offset = 0 ; offset < output.size() ; offset += 256) {
    std::size_t size = std::min(std::size_t{256}, output.size() - offset);
    if(::getentropy(output.data() + offset, size) != 0) {
      throw anch::crypto::CryptoError(std::string("getentropy: ") + std::strerror(errno));
    }
  }
}

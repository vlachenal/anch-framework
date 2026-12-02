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
/*
 * Differential fuzzer of anch-crypto backends: the experimental backend gives the same results as OpenSSL.
 *
 * The first byte selects the operation and the algorithm, the next bytes the sizes, the remaining bytes give the
 * keys, nonces and data:
 * - digests: same digest, data added in chunks of the selected size by the experimental backend
 * - HMAC: same code for a key of the selected size (longer than a block or not)
 * - HKDF: same derived bytes for the selected sizes
 * - AES-GCM: same sealed message ; the remaining bytes opened as a sealed message are refused by both backends, or
 *   opened to the same message by both
 * Any difference aborts.
 */
#include "crypto/aead.hpp"
#include "crypto/digest.hpp"
#include "crypto/experimental.hpp"
#include "crypto/kdf.hpp"
#include "crypto/mac.hpp"
#include "crypto/openssl.hpp"
#include "crypto/secretKey.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>

using anch::crypto::Experimental;
using anch::crypto::OpenSSL;

namespace {

  /*! Input reader: bytes are consumed from the beginning, missing bytes are zeros */
  class Reader {

  private:
    /*! Remaining bytes */
    std::span<const std::byte> _data;

  public:
    /*!
     * \ref Reader constructor
     *
     * \param data the fuzzer input
     */
    explicit Reader(std::span<const std::byte> data): _data(data) {}

    /*!
     * Next byte
     *
     * \return the byte (0 at the end)
     */
    std::size_t byte() {
      if(_data.empty()) {
	return 0;
      }
      std::size_t value = std::to_integer<std::size_t>(_data.front());
      _data = _data.subspan(1);
      return value;
    }

    /*!
     * Next bytes
     *
     * \param size the number of bytes (at most the remaining bytes)
     *
     * \return the bytes
     */
    std::span<const std::byte> bytes(std::size_t size) {
      std::span<const std::byte> result = _data.first(std::min(size, _data.size()));
      _data = _data.subspan(result.size());
      return result;
    }

    /*!
     * Remaining bytes
     *
     * \return the bytes
     */
    std::span<const std::byte> rest() {
      return bytes(_data.size());
    }

  };

  /*!
   * Abort when results differ
   *
   * \param experimental the experimental backend result
   * \param openssl the OpenSSL backend result
   */
  void
  same(std::span<const std::byte> experimental, std::span<const std::byte> openssl) {
    if(!std::ranges::equal(experimental, openssl)) {
      std::abort();
    }
  }

  /*!
   * Digest: data added in chunks by the experimental backend
   *
   * \param input the input
   */
  template<typename A>
  void
  digest(Reader& input) {
    std::size_t chunk = input.byte() + 1;
    std::span<const std::byte> data = input.rest();
    anch::crypto::Digest<A, Experimental> experimental;
    for(std::size_t offset = 0 ; offset < data.size() ; offset += chunk) {
      experimental.update(data.subspan(offset, std::min(chunk, data.size() - offset)));
    }
    same(experimental.finish(), anch::crypto::Digest<A, OpenSSL>::of(data));
  }

  /*!
   * HMAC with a key of the selected size
   *
   * \param input the input
   */
  template<typename H>
  void
  hmac(Reader& input) {
    anch::crypto::SecretKey key(input.bytes(input.byte()));
    std::span<const std::byte> data = input.rest();
    same(anch::crypto::Mac<anch::crypto::Hmac<H>, Experimental>::of(key, data),
	 anch::crypto::Mac<anch::crypto::Hmac<H>, OpenSSL>::of(key, data));
  }

  /*!
   * HKDF with the selected sizes
   *
   * \param input the input
   */
  template<typename H>
  void
  hkdf(Reader& input) {
    std::size_t high = input.byte();
    std::size_t size = (high << 8 | input.byte()) % (255 * H::size) + 1;
    anch::crypto::SecretKey secret(input.bytes(input.byte()));
    std::span<const std::byte> salt = input.bytes(input.byte());
    std::span<const std::byte> info = input.rest();
    same(anch::crypto::Kdf<anch::crypto::Hkdf<H>, Experimental>::derive(secret, size, salt, info).bytes(),
	 anch::crypto::Kdf<anch::crypto::Hkdf<H>, OpenSSL>::derive(secret, size, salt, info).bytes());
  }

  /*!
   * AES-GCM: same sealed message, same answer to the opening of arbitrary bytes
   *
   * \param input the input
   */
  template<typename A>
  void
  gcm(Reader& input) {
    anch::crypto::SecretKey key(A::keySize);
    std::ranges::copy(input.bytes(A::keySize), key.bytes().begin());
    typename anch::crypto::Aead<A, OpenSSL>::Nonce nonce{};
    std::ranges::copy(input.bytes(A::nonceSize), nonce.begin());
    std::span<const std::byte> aad = input.bytes(input.byte());
    std::span<const std::byte> data = input.rest();
    anch::crypto::Aead<A, Experimental> experimental(key);
    anch::crypto::Aead<A, OpenSSL> openssl(key);
    // Data as a message
    auto sealed = openssl.sealWithNonce(nonce, data, aad);
    same(experimental.sealWithNonce(nonce, data, aad), sealed);
    auto opened = experimental.openWithNonce(nonce, sealed, aad);
    if(!opened || !std::ranges::equal(*opened, data)) {
      std::abort();
    }
    // Data as a sealed message (ciphertext and tag): refused by both, or opened to the same message
    auto openedExperimental = experimental.openWithNonce(nonce, data, aad);
    auto openedOpenssl = openssl.openWithNonce(nonce, data, aad);
    if(openedExperimental.has_value() != openedOpenssl.has_value()) {
      std::abort();
    }
    if(openedExperimental) {
      same(*openedExperimental, *openedOpenssl);
    } else if(openedExperimental.error() != openedOpenssl.error()) {
      std::abort();
    }
  }

}

extern "C" int
LLVMFuzzerTestOneInput(const uint8_t* data, std::size_t size) {
  Reader input(std::as_bytes(std::span(data, size)));
  switch(input.byte() % 20) {
  case 0: digest<anch::crypto::Md5>(input); break;
  case 1: digest<anch::crypto::Sha1>(input); break;
  case 2: digest<anch::crypto::Sha224>(input); break;
  case 3: digest<anch::crypto::Sha256>(input); break;
  case 4: digest<anch::crypto::Sha384>(input); break;
  case 5: digest<anch::crypto::Sha512>(input); break;
  case 6: hmac<anch::crypto::Md5>(input); break;
  case 7: hmac<anch::crypto::Sha1>(input); break;
  case 8: hmac<anch::crypto::Sha224>(input); break;
  case 9: hmac<anch::crypto::Sha256>(input); break;
  case 10: hmac<anch::crypto::Sha384>(input); break;
  case 11: hmac<anch::crypto::Sha512>(input); break;
  case 12: hkdf<anch::crypto::Sha1>(input); break;
  case 13: hkdf<anch::crypto::Sha256>(input); break;
  case 14: hkdf<anch::crypto::Sha384>(input); break;
  case 15: hkdf<anch::crypto::Sha512>(input); break;
  case 16: case 17: gcm<anch::crypto::Aes128Gcm>(input); break;
  default: gcm<anch::crypto::Aes256Gcm>(input); break;
  }
  return 0;
}

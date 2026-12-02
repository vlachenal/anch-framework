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

#include <concepts>
#include <cstddef>


namespace anch::crypto {

  // Hash functions +
  /*!
   * \brief MD5 hash function (RFC 1321)
   *
   * Broken: only for checksums and name based UUID (version 3), never for security.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  struct Md5 {
    /*! Digest size in bytes */
    static constexpr std::size_t size = 16;
    /*! Block size in bytes */
    static constexpr std::size_t blockSize = 64;
  };

  /*!
   * \brief SHA-1 hash function (FIPS 180-4)
   *
   * Broken (collisions): only for checksums, name based UUID (version 5) and legacy protocols.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  struct Sha1 {
    /*! Digest size in bytes */
    static constexpr std::size_t size = 20;
    /*! Block size in bytes */
    static constexpr std::size_t blockSize = 64;
  };

  /*!
   * \brief SHA-224 hash function (FIPS 180-4)
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  struct Sha224 {
    /*! Digest size in bytes */
    static constexpr std::size_t size = 28;
    /*! Block size in bytes */
    static constexpr std::size_t blockSize = 64;
  };

  /*!
   * \brief SHA-256 hash function (FIPS 180-4)
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  struct Sha256 {
    /*! Digest size in bytes */
    static constexpr std::size_t size = 32;
    /*! Block size in bytes */
    static constexpr std::size_t blockSize = 64;
  };

  /*!
   * \brief SHA-384 hash function (FIPS 180-4)
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  struct Sha384 {
    /*! Digest size in bytes */
    static constexpr std::size_t size = 48;
    /*! Block size in bytes */
    static constexpr std::size_t blockSize = 128;
  };

  /*!
   * \brief SHA-512 hash function (FIPS 180-4)
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  struct Sha512 {
    /*! Digest size in bytes */
    static constexpr std::size_t size = 64;
    /*! Block size in bytes */
    static constexpr std::size_t blockSize = 128;
  };

  /*!
   * \brief SHA3-256 hash function (FIPS 202)
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  struct Sha3_256 {
    /*! Digest size in bytes */
    static constexpr std::size_t size = 32;
    /*! Block size (rate) in bytes */
    static constexpr std::size_t blockSize = 136;
  };

  /*!
   * \brief SHA3-512 hash function (FIPS 202)
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  struct Sha3_512 {
    /*! Digest size in bytes */
    static constexpr std::size_t size = 64;
    /*! Block size (rate) in bytes */
    static constexpr std::size_t blockSize = 72;
  };

  /*!
   * \brief Hash function algorithm: digest and block sizes
   *
   * \since 0.3
   */
  template<typename A>
  concept HashAlgorithm = requires {
    { A::size } -> std::convertible_to<std::size_t>;
    { A::blockSize } -> std::convertible_to<std::size_t>;
  };
  // Hash functions -

  // Message authentication codes +
  /*!
   * \brief HMAC (RFC 2104) with a hash function
   *
   * \tparam H the hash function
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  template<HashAlgorithm H>
  struct Hmac {
    /*! Hash function */
    using Hash = H;
    /*! Authentication code size in bytes */
    static constexpr std::size_t size = H::size;
  };

  /*!
   * \brief HMAC algorithm
   *
   * \since 0.3
   */
  template<typename A>
  concept HmacAlgorithm = requires { typename A::Hash; } && std::same_as<A, Hmac<typename A::Hash>>;
  // Message authentication codes -

  // Key derivation functions +
  /*!
   * \brief HKDF (RFC 5869) with a hash function
   *
   * Derives keys from a secret which is already random (a key, a Diffie-Hellman shared secret) ; never from a
   * password.
   *
   * \tparam H the hash function
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  template<HashAlgorithm H>
  struct Hkdf {
    /*! Hash function */
    using Hash = H;
  };

  /*!
   * \brief HKDF algorithm
   *
   * \since 0.3
   */
  template<typename A>
  concept HkdfAlgorithm = requires { typename A::Hash; } && std::same_as<A, Hkdf<typename A::Hash>>;
  // Key derivation functions -

  // Authenticated encryption +
  /*!
   * \brief AES-128 in GCM mode (NIST SP 800-38D), 96 bits nonces and 128 bits tags
   *
   * A nonce must never be used twice with the same key. With random nonces, a key encrypts at most 2^32 messages.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  struct Aes128Gcm {
    /*! Key size in bytes */
    static constexpr std::size_t keySize = 16;
    /*! Nonce size in bytes */
    static constexpr std::size_t nonceSize = 12;
    /*! Authentication tag size in bytes */
    static constexpr std::size_t tagSize = 16;
  };

  /*!
   * \brief AES-256 in GCM mode (NIST SP 800-38D), 96 bits nonces and 128 bits tags
   *
   * A nonce must never be used twice with the same key. With random nonces, a key encrypts at most 2^32 messages.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  struct Aes256Gcm {
    /*! Key size in bytes */
    static constexpr std::size_t keySize = 32;
    /*! Nonce size in bytes */
    static constexpr std::size_t nonceSize = 12;
    /*! Authentication tag size in bytes */
    static constexpr std::size_t tagSize = 16;
  };

  /*!
   * \brief ChaCha20-Poly1305 (RFC 8439)
   *
   * Constant time without hardware support (unlike AES). A nonce must never be used twice with the same key. With
   * random nonces, a key encrypts at most 2^32 messages.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  struct ChaCha20Poly1305 {
    /*! Key size in bytes */
    static constexpr std::size_t keySize = 32;
    /*! Nonce size in bytes */
    static constexpr std::size_t nonceSize = 12;
    /*! Authentication tag size in bytes */
    static constexpr std::size_t tagSize = 16;
  };

  /*!
   * \brief Authenticated encryption with associated data (AEAD) algorithm: key, nonce and tag sizes
   *
   * \since 0.3
   */
  template<typename A>
  concept AeadAlgorithm = requires {
    { A::keySize } -> std::convertible_to<std::size_t>;
    { A::nonceSize } -> std::convertible_to<std::size_t>;
    { A::tagSize } -> std::convertible_to<std::size_t>;
  };
  // Authenticated encryption -

}  // anch::crypto

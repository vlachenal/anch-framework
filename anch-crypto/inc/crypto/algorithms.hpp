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

  // Key wrap +
  /*!
   * \brief AES-128 key wrap (KW, RFC 3394)
   *
   * Wraps keys of at least 16 bytes, whose size is a multiple of 8.
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  struct Aes128Kw {
    /*! Size in bytes of the key which wraps the other ones */
    static constexpr std::size_t keySize = 16;
    /*! Padding: none */
    static constexpr bool padded = false;
  };

  /*!
   * \brief AES-192 key wrap (KW, RFC 3394)
   *
   * Wraps keys of at least 16 bytes, whose size is a multiple of 8.
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  struct Aes192Kw {
    /*! Size in bytes of the key which wraps the other ones */
    static constexpr std::size_t keySize = 24;
    /*! Padding: none */
    static constexpr bool padded = false;
  };

  /*!
   * \brief AES-256 key wrap (KW, RFC 3394)
   *
   * Wraps keys of at least 16 bytes, whose size is a multiple of 8.
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  struct Aes256Kw {
    /*! Size in bytes of the key which wraps the other ones */
    static constexpr std::size_t keySize = 32;
    /*! Padding: none */
    static constexpr bool padded = false;
  };

  /*!
   * \brief AES-128 key wrap with padding (KWP, RFC 5649)
   *
   * Wraps keys of any size but 0.
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  struct Aes128Kwp {
    /*! Size in bytes of the key which wraps the other ones */
    static constexpr std::size_t keySize = 16;
    /*! Padding: keys of any size */
    static constexpr bool padded = true;
  };

  /*!
   * \brief AES-192 key wrap with padding (KWP, RFC 5649)
   *
   * Wraps keys of any size but 0.
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  struct Aes192Kwp {
    /*! Size in bytes of the key which wraps the other ones */
    static constexpr std::size_t keySize = 24;
    /*! Padding: keys of any size */
    static constexpr bool padded = true;
  };

  /*!
   * \brief AES-256 key wrap with padding (KWP, RFC 5649)
   *
   * Wraps keys of any size but 0.
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  struct Aes256Kwp {
    /*! Size in bytes of the key which wraps the other ones */
    static constexpr std::size_t keySize = 32;
    /*! Padding: keys of any size */
    static constexpr bool padded = true;
  };

  /*!
   * \brief Key wrap algorithm: size of the wrapping key, and padding
   *
   * \since 0.6
   */
  template<typename A>
  concept KeyWrapAlgorithm = requires {
    { A::keySize } -> std::convertible_to<std::size_t>;
    { A::padded } -> std::convertible_to<bool>;
  };
  // Key wrap -

  // Signatures +
  /*!
   * \brief Type of an asymmetric key: RSA, elliptic curve (NIST P-256, P-384, P-521) or Ed25519
   *
   * \since 0.5
   */
  enum class KeyType {
    /*! RSA */
    RSA,
    /*! Elliptic curve NIST P-256 ( \c secp256r1 ) */
    P256,
    /*! Elliptic curve NIST P-384 ( \c secp384r1 ) */
    P384,
    /*! Elliptic curve NIST P-521 ( \c secp521r1 ) */
    P521,
    /*! Edwards curve Ed25519 (RFC 8032) */
    ED25519,
  };

  /*!
   * \brief Elliptic curve NIST P-256 ( \c secp256r1 )
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct P256 {
    /*! Key type */
    static constexpr KeyType keyType = KeyType::P256;
    /*! Size of a coordinate in bytes */
    static constexpr std::size_t size = 32;
  };

  /*!
   * \brief Elliptic curve NIST P-384 ( \c secp384r1 )
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct P384 {
    /*! Key type */
    static constexpr KeyType keyType = KeyType::P384;
    /*! Size of a coordinate in bytes */
    static constexpr std::size_t size = 48;
  };

  /*!
   * \brief Elliptic curve NIST P-521 ( \c secp521r1 )
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct P521 {
    /*! Key type */
    static constexpr KeyType keyType = KeyType::P521;
    /*! Size of a coordinate in bytes */
    static constexpr std::size_t size = 66;
  };

  /*!
   * \brief Elliptic curve of ECDSA: key type and size of a coordinate
   *
   * \since 0.5
   */
  template<typename C>
  concept EcCurve = requires {
    { C::keyType } -> std::convertible_to<KeyType>;
    { C::size } -> std::convertible_to<std::size_t>;
  };

  /*!
   * \brief RSASSA-PKCS1-v1_5 signature (RFC 8017) with a hash function ( \c RS256 of JWS with \ref Sha256 )
   *
   * \tparam H the hash function
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  template<HashAlgorithm H>
  struct RsaPkcs1 {
    /*! Hash function */
    using Hash = H;
    /*! Key type */
    static constexpr KeyType keyType = KeyType::RSA;
  };

  /*!
   * \brief RSASSA-PSS signature (RFC 8017) with a hash function, MGF1 with the same hash function and a salt of the
   * hash size ( \c PS256 of JWS with \ref Sha256 )
   *
   * \tparam H the hash function
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  template<HashAlgorithm H>
  struct RsaPss {
    /*! Hash function */
    using Hash = H;
    /*! Key type */
    static constexpr KeyType keyType = KeyType::RSA;
  };

  /*!
   * \brief ECDSA signature (FIPS 186-4) on a curve with a hash function ( \c ES256 of JWS with \ref P256 and
   * \ref Sha256 )
   *
   * Signatures are the concatenation of \c r and \c s , each of the size of a coordinate (format of JWS, not the
   * DER format of X.509 and TLS).
   *
   * \tparam C the curve
   * \tparam H the hash function
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  template<EcCurve C, HashAlgorithm H>
  struct Ecdsa {
    /*! Curve */
    using Curve = C;
    /*! Hash function */
    using Hash = H;
    /*! Key type */
    static constexpr KeyType keyType = C::keyType;
    /*! Signature size in bytes */
    static constexpr std::size_t size = 2 * C::size;
  };

  /*!
   * \brief Ed25519 signature (RFC 8032, pure: the message is not hashed before) ( \c EdDSA of JWS)
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct Ed25519 {
    /*! Key type */
    static constexpr KeyType keyType = KeyType::ED25519;
    /*! Signature size in bytes */
    static constexpr std::size_t size = 64;
  };

  /*!
   * \brief Signature algorithm: type of its keys
   *
   * \since 0.5
   */
  template<typename A>
  concept SignatureAlgorithm = requires { { A::keyType } -> std::convertible_to<KeyType>; };
  // Signatures -

}  // anch::crypto

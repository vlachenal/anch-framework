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

#include "anch-crypto-experimental-export.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "crypto/algorithms.hpp"
#include "crypto/backend.hpp"
#include "crypto/experimental/cipher/aes128.hpp"
#include "crypto/experimental/cipher/aes256.hpp"
#include "crypto/experimental/hash/md5.hpp"
#include "crypto/experimental/hash/sha1.hpp"
#include "crypto/experimental/hash/sha224.hpp"
#include "crypto/experimental/hash/sha256.hpp"
#include "crypto/experimental/hash/sha384.hpp"
#include "crypto/experimental/hash/sha512.hpp"


namespace anch::crypto::experimental {

  // Algorithms +
  /*!
   * \brief Historical implementation of an algorithm: specialized for each algorithm of the experimental backend
   *
   * \since 0.3
   */
  template<typename A>
  struct Implementation;

  /*! MD5 */
  template<>
  struct Implementation<anch::crypto::Md5> {
    /*! Implementation */
    using type = anch::crypto::experimental::MD5;
  };

  /*! SHA-1 */
  template<>
  struct Implementation<anch::crypto::Sha1> {
    /*! Implementation */
    using type = anch::crypto::experimental::SHA1;
  };

  /*! SHA-224 */
  template<>
  struct Implementation<anch::crypto::Sha224> {
    /*! Implementation */
    using type = anch::crypto::experimental::SHA224;
  };

  /*! SHA-256 */
  template<>
  struct Implementation<anch::crypto::Sha256> {
    /*! Implementation */
    using type = anch::crypto::experimental::SHA256;
  };

  /*! SHA-384 */
  template<>
  struct Implementation<anch::crypto::Sha384> {
    /*! Implementation */
    using type = anch::crypto::experimental::SHA384;
  };

  /*! SHA-512 */
  template<>
  struct Implementation<anch::crypto::Sha512> {
    /*! Implementation */
    using type = anch::crypto::experimental::SHA512;
  };

  /*! AES-128 (GCM) */
  template<>
  struct Implementation<anch::crypto::Aes128Gcm> {
    /*! Implementation */
    using type = anch::crypto::experimental::AES128;
  };

  /*! AES-256 (GCM) */
  template<>
  struct Implementation<anch::crypto::Aes256Gcm> {
    /*! Implementation */
    using type = anch::crypto::experimental::AES256;
  };

  /*!
   * \brief Algorithm which has an historical implementation
   *
   * \since 0.3
   */
  template<typename A>
  concept Implemented = requires { typename Implementation<A>::type; };
  // Algorithms -

  // Digests +
  /*!
   * \brief Incremental digest of an historical hash implementation (friend of \ref anch::crypto::experimental::Hash )
   *
   * \tparam H the hash implementation ( \ref anch::crypto::experimental::SHA256 , ...)
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  template<typename H>
  class HashDigest {

    // Attributes +
  private:
    /*! Hash implementation */
    H _hash;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref HashDigest constructor: new digest
     */
    HashDigest();
    // Constructors -

    // Methods +
  public:
    /*!
     * Add data
     *
     * \param data the data
     */
    void update(std::span<const std::byte> data);

    /*!
     * Write the digest and start a new one
     *
     * \param output the digest
     */
    void finish(std::span<std::byte> output);

  private:
    /*!
     * Hash implementation, through its base class (protected methods)
     *
     * \return the hash
     */
    anch::crypto::experimental::Hash<H::getOutputSize(), H::getBlockSize()>& hash();
    // Methods -

  };

  /*!
   * \brief Digest of a hash function
   *
   * \since 0.3
   */
  template<typename A>
  requires Implemented<A> && anch::crypto::HashAlgorithm<A>
  class DigestOf: public HashDigest<typename Implementation<A>::type> {
    static_assert(Implementation<A>::type::getOutputSize() == A::size, "digest size");
    static_assert(Implementation<A>::type::getBlockSize() == A::blockSize, "block size");
  };
  // Digests -

  // HMAC +
  /*!
   * \brief HMAC (RFC 2104) with a hash function of the experimental backend
   *
   * The key is hashed when it is longer than the block, then the inner and outer padded keys are kept (erased when
   * the object is destroyed).
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  template<typename A>
  requires anch::crypto::HmacAlgorithm<A> && Implemented<typename A::Hash>
  class HmacOf {

    // Attributes +
  private:
    /*! Hash function */
    using H = typename A::Hash;

    /*! Inner padded key */
    std::array<std::byte, H::blockSize> _innerPad;

    /*! Outer padded key */
    std::array<std::byte, H::blockSize> _outerPad;

    /*! Inner digest */
    DigestOf<H> _inner;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref HmacOf constructor
     *
     * \param key the key
     */
    explicit HmacOf(std::span<const std::byte> key);
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref HmacOf destructor: padded keys are erased
     */
    ~HmacOf() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Add data
     *
     * \param data the data
     */
    void update(std::span<const std::byte> data);

    /*!
     * Write the code and start a new one with the same key
     *
     * \param output the code
     */
    void finish(std::span<std::byte> output);
    // Methods -

  };
  // HMAC -

  // HKDF +
  /*!
   * \brief HKDF (RFC 5869) with the HMAC of the experimental backend
   *
   * \since 0.3
   */
  template<typename A>
  requires anch::crypto::HkdfAlgorithm<A> && Implemented<typename A::Hash>
  struct HkdfOf {
    /*!
     * Derive bytes
     *
     * \param key the input key material
     * \param salt the salt (zeros when empty)
     * \param info the context
     * \param output the derived bytes (at most 255 times the digest size)
     *
     * \throw CryptoError output too large
     */
    static void derive(std::span<const std::byte> key,
		       std::span<const std::byte> salt,
		       std::span<const std::byte> info,
		       std::span<std::byte> output);
  };
  // HKDF -

  // GCM +
  /*!
   * GHASH of GCM (NIST SP 800-38D): hash of the associated data, the ciphertext and their sizes
   *
   * Multiplications in GF(2^128) are computed bit by bit with masks (no table, no branch on data).
   *
   * \param hashKey the hash subkey (block of zeros encrypted with the key)
   * \param aad the associated data
   * \param ciphertext the ciphertext
   * \param output the hash
   *
   * \since 0.3
   */
  ANCH_CRYPTO_EXPERIMENTAL_EXPORT void ghash(std::span<const std::byte, 16> hashKey,
					     std::span<const std::byte> aad,
					     std::span<const std::byte> ciphertext,
					     std::span<std::byte, 16> output);

  /*!
   * \brief AES in GCM mode (NIST SP 800-38D, 96 bits nonces) with the historical AES implementation
   *
   * The software AES (without AES-NI) reads tables indexed by secret data: it leaks its key through cache timings.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  template<typename A>
  requires Implemented<A> && anch::crypto::AeadAlgorithm<A>
  class GcmOf {

    // Attributes +
  private:
    /*! Block cipher */
    using Cipher = typename Implementation<A>::type;

    /*! Block */
    using Block = std::array<uint8_t, 16>;

    /*! Block cipher with its expanded key */
    Cipher _cipher;

    /*! Hash subkey */
    std::array<std::byte, 16> _hashKey;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref GcmOf constructor
     *
     * \param key the key ( \c A::keySize bytes)
     *
     * \throw std::invalid_argument wrong key size
     */
    explicit GcmOf(std::span<const std::byte> key);
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref GcmOf destructor: the hash subkey is erased
     */
    ~GcmOf() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Encrypt and authenticate
     *
     * \param nonce the nonce (12 bytes)
     * \param aad the associated data
     * \param plaintext the message
     * \param ciphertext the encrypted message (plaintext size)
     * \param tag the authentication tag (16 bytes)
     */
    void seal(std::span<const std::byte> nonce,
	      std::span<const std::byte> aad,
	      std::span<const std::byte> plaintext,
	      std::span<std::byte> ciphertext,
	      std::span<std::byte> tag);

    /*!
     * Check, then decrypt
     *
     * \param nonce the nonce (12 bytes)
     * \param aad the associated data
     * \param ciphertext the encrypted message
     * \param tag the authentication tag (16 bytes)
     * \param plaintext the message (ciphertext size ; not written when authentication fails)
     *
     * \return \c false when authentication fails
     */
    bool open(std::span<const std::byte> nonce,
	      std::span<const std::byte> aad,
	      std::span<const std::byte> ciphertext,
	      std::span<const std::byte> tag,
	      std::span<std::byte> plaintext);

  private:
    /*!
     * Block cipher with a key
     *
     * \param key the key
     *
     * \return the block cipher
     */
    static Cipher makeCipher(std::span<const std::byte> key);

    /*!
     * Pre-counter block ( \c J0 : nonce and 1), sizes check
     *
     * \param nonce the nonce
     * \param size the message size
     * \param tag the tag size
     *
     * \return the pre-counter block
     */
    static Block counterBlock(std::span<const std::byte> nonce, std::size_t size, std::size_t tag);

    /*!
     * Encrypt (or decrypt) with the counters following the pre-counter block
     *
     * \param counter the pre-counter block
     * \param input the input
     * \param output the output (input size)
     */
    void counterMode(Block counter, std::span<const std::byte> input, std::span<std::byte> output);

    /*!
     * Authentication tag
     *
     * \param counter the pre-counter block
     * \param aad the associated data
     * \param ciphertext the ciphertext
     * \param tag the authentication tag
     */
    void computeTag(const Block& counter,
		    std::span<const std::byte> aad,
		    std::span<const std::byte> ciphertext,
		    std::span<std::byte, 16> tag);
    // Methods -

  };
  // GCM -

  /*!
   * Random bytes of the operating system ( \c getentropy )
   *
   * \param output the bytes to fill
   *
   * \throw CryptoError the generator failed
   *
   * \since 0.3
   */
  ANCH_CRYPTO_EXPERIMENTAL_EXPORT void randomBytes(std::span<std::byte> output);

}  // anch::crypto::experimental

namespace anch::crypto {

  /*!
   * \brief Experimental backend: historical implementations of AnCH (not audited, never use it for security)
   *
   * Hash functions ( \ref Md5 , \ref Sha1 , SHA-2), \ref Hmac , \ref Hkdf , \ref Aes128Gcm , \ref Aes256Gcm (software
   * AES leaks its key through cache timings without AES-NI) and random bytes of the operating system. SHA-3 and
   * ChaCha20-Poly1305 are not provided: they are refused at compile time.\n
   * It is never the default backend: it is named explicitly (library \c anch::crypto-experimental ).
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  struct Experimental {

    /*! Digest */
    template<typename A>
    requires experimental::Implemented<A> && HashAlgorithm<A>
    using Digest = experimental::DigestOf<A>;

    /*! Message authentication code */
    template<typename A>
    requires HmacAlgorithm<A> && experimental::Implemented<typename A::Hash>
    using Mac = experimental::HmacOf<A>;

    /*! Authenticated encryption */
    template<typename A>
    requires experimental::Implemented<A> && AeadAlgorithm<A>
    using Aead = experimental::GcmOf<A>;

    /*! Key derivation */
    template<typename A>
    requires HkdfAlgorithm<A> && experimental::Implemented<typename A::Hash>
    using Kdf = experimental::HkdfOf<A>;

    /*!
     * Random bytes
     *
     * \param output the bytes to fill
     */
    static void random(std::span<std::byte> output) {
      anch::crypto::experimental::randomBytes(output);
    }

  };

}  // anch::crypto

#include "crypto/impl/experimental.hpp"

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

#include "anch-crypto-export.hpp"

#include <concepts>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include "crypto/algorithms.hpp"
#include "crypto/backend.hpp"
#include "crypto/opensslKeys.hpp"

// OpenSSL types (declared to not include OpenSSL headers)
struct evp_md_ctx_st;
struct evp_md_st;
struct evp_mac_ctx_st;
struct evp_cipher_ctx_st;


namespace anch::crypto::openssl {

  /*!
   * \brief OpenSSL name of an algorithm: specialized for each algorithm of the OpenSSL backend
   *
   * \since 0.3
   */
  template<typename A>
  struct Name;

  /*! \c MD5 */
  template<>
  struct Name<anch::crypto::Md5> {
    /*! OpenSSL name */
    static constexpr const char* value = "MD5";
  };

  /*! \c SHA1 */
  template<>
  struct Name<anch::crypto::Sha1> {
    /*! OpenSSL name */
    static constexpr const char* value = "SHA1";
  };

  /*! \c SHA2-224 */
  template<>
  struct Name<anch::crypto::Sha224> {
    /*! OpenSSL name */
    static constexpr const char* value = "SHA2-224";
  };

  /*! \c SHA2-256 */
  template<>
  struct Name<anch::crypto::Sha256> {
    /*! OpenSSL name */
    static constexpr const char* value = "SHA2-256";
  };

  /*! \c SHA2-384 */
  template<>
  struct Name<anch::crypto::Sha384> {
    /*! OpenSSL name */
    static constexpr const char* value = "SHA2-384";
  };

  /*! \c SHA2-512 */
  template<>
  struct Name<anch::crypto::Sha512> {
    /*! OpenSSL name */
    static constexpr const char* value = "SHA2-512";
  };

  /*! \c SHA3-256 */
  template<>
  struct Name<anch::crypto::Sha3_256> {
    /*! OpenSSL name */
    static constexpr const char* value = "SHA3-256";
  };

  /*! \c SHA3-512 */
  template<>
  struct Name<anch::crypto::Sha3_512> {
    /*! OpenSSL name */
    static constexpr const char* value = "SHA3-512";
  };

  /*! \c AES-128-GCM */
  template<>
  struct Name<anch::crypto::Aes128Gcm> {
    /*! OpenSSL name */
    static constexpr const char* value = "AES-128-GCM";
  };

  /*! \c AES-256-GCM */
  template<>
  struct Name<anch::crypto::Aes256Gcm> {
    /*! OpenSSL name */
    static constexpr const char* value = "AES-256-GCM";
  };

  /*! \c ChaCha20-Poly1305 */
  template<>
  struct Name<anch::crypto::ChaCha20Poly1305> {
    /*! OpenSSL name */
    static constexpr const char* value = "ChaCha20-Poly1305";
  };

  /*! \c AES-128-WRAP */
  template<>
  struct Name<anch::crypto::Aes128Kw> {
    /*! OpenSSL name */
    static constexpr const char* value = "AES-128-WRAP";
  };

  /*! \c AES-192-WRAP */
  template<>
  struct Name<anch::crypto::Aes192Kw> {
    /*! OpenSSL name */
    static constexpr const char* value = "AES-192-WRAP";
  };

  /*! \c AES-256-WRAP */
  template<>
  struct Name<anch::crypto::Aes256Kw> {
    /*! OpenSSL name */
    static constexpr const char* value = "AES-256-WRAP";
  };

  /*! \c AES-128-WRAP-PAD */
  template<>
  struct Name<anch::crypto::Aes128Kwp> {
    /*! OpenSSL name */
    static constexpr const char* value = "AES-128-WRAP-PAD";
  };

  /*! \c AES-192-WRAP-PAD */
  template<>
  struct Name<anch::crypto::Aes192Kwp> {
    /*! OpenSSL name */
    static constexpr const char* value = "AES-192-WRAP-PAD";
  };

  /*! \c AES-256-WRAP-PAD */
  template<>
  struct Name<anch::crypto::Aes256Kwp> {
    /*! OpenSSL name */
    static constexpr const char* value = "AES-256-WRAP-PAD";
  };

  /*!
   * \brief Algorithm which has an OpenSSL name
   *
   * \since 0.3
   */
  template<typename A>
  concept Named = requires { { Name<A>::value } -> std::convertible_to<const char*>; };

  /*!
   * \brief OpenSSL digest ( \c EVP_MD )
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_CRYPTO_EXPORT DigestContext {

    // Attributes +
  private:
    /*! Hash function */
    ::evp_md_st* _md;

    /*! Context */
    ::evp_md_ctx_st* _ctx;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref DigestContext constructor
     *
     * \param name the OpenSSL hash function name
     * \param size the expected digest size
     *
     * \throw CryptoError unknown hash function, unexpected size or OpenSSL failure
     */
    DigestContext(const char* name, std::size_t size);

    /*!
     * \ref DigestContext move constructor: the moved object can only be destroyed or assigned
     *
     * \param other the object to move
     */
    DigestContext(DigestContext&& other) noexcept;

    /*! Not copyable */
    DigestContext(const DigestContext&) = delete;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref DigestContext destructor
     */
    ~DigestContext() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Move assignment: the moved object can only be destroyed or assigned
     *
     * \param other the object to move
     *
     * \return \c this
     */
    DigestContext& operator=(DigestContext&& other) noexcept;

    /*! Not copyable */
    DigestContext& operator=(const DigestContext&) = delete;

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
    // Methods -

  };

  /*!
   * \brief OpenSSL HMAC ( \c EVP_MAC )
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_CRYPTO_EXPORT HmacContext {

    // Attributes +
  private:
    /*! Context */
    ::evp_mac_ctx_st* _ctx;

    /*! Code size */
    std::size_t _size;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref HmacContext constructor
     *
     * \param digest the OpenSSL hash function name
     * \param size the expected code size
     * \param key the key
     *
     * \throw CryptoError unknown hash function or OpenSSL failure
     */
    HmacContext(const char* digest, std::size_t size, std::span<const std::byte> key);

    /*!
     * \ref HmacContext move constructor: the moved object can only be destroyed or assigned
     *
     * \param other the object to move
     */
    HmacContext(HmacContext&& other) noexcept;

    /*! Not copyable */
    HmacContext(const HmacContext&) = delete;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref HmacContext destructor
     */
    ~HmacContext() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Move assignment: the moved object can only be destroyed or assigned
     *
     * \param other the object to move
     *
     * \return \c this
     */
    HmacContext& operator=(HmacContext&& other) noexcept;

    /*! Not copyable */
    HmacContext& operator=(const HmacContext&) = delete;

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

  /*!
   * \brief OpenSSL AEAD cipher ( \c EVP_CIPHER )
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_CRYPTO_EXPORT AeadContext {

    // Attributes +
  private:
    /*! Encryption context (key set) */
    ::evp_cipher_ctx_st* _seal;

    /*! Decryption context (key set) */
    ::evp_cipher_ctx_st* _open;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref AeadContext constructor
     *
     * \param cipher the OpenSSL cipher name
     * \param nonceSize the nonce size
     * \param key the key
     *
     * \throw CryptoError unknown cipher, unexpected key or nonce size, or OpenSSL failure
     */
    AeadContext(const char* cipher, std::size_t nonceSize, std::span<const std::byte> key);

    /*!
     * \ref AeadContext move constructor: the moved object can only be destroyed or assigned
     *
     * \param other the object to move
     */
    AeadContext(AeadContext&& other) noexcept;

    /*! Not copyable */
    AeadContext(const AeadContext&) = delete;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref AeadContext destructor
     */
    ~AeadContext() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Move assignment: the moved object can only be destroyed or assigned
     *
     * \param other the object to move
     *
     * \return \c this
     */
    AeadContext& operator=(AeadContext&& other) noexcept;

    /*! Not copyable */
    AeadContext& operator=(const AeadContext&) = delete;

    /*!
     * Encrypt and authenticate
     *
     * \param nonce the nonce
     * \param aad the associated data
     * \param plaintext the message
     * \param ciphertext the encrypted message (plaintext size)
     * \param tag the authentication tag
     */
    void seal(std::span<const std::byte> nonce,
	      std::span<const std::byte> aad,
	      std::span<const std::byte> plaintext,
	      std::span<std::byte> ciphertext,
	      std::span<std::byte> tag);

    /*!
     * Decrypt and check
     *
     * \param nonce the nonce
     * \param aad the associated data
     * \param ciphertext the encrypted message
     * \param tag the authentication tag
     * \param plaintext the message (ciphertext size ; to erase when authentication fails)
     *
     * \return \c false when authentication fails
     */
    bool open(std::span<const std::byte> nonce,
	      std::span<const std::byte> aad,
	      std::span<const std::byte> ciphertext,
	      std::span<const std::byte> tag,
	      std::span<std::byte> plaintext);
    // Methods -

  };

  /*!
   * \brief OpenSSL key wrap cipher ( \c EVP_CIPHER )
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  class ANCH_CRYPTO_EXPORT KeyWrapContext {

    // Attributes +
  private:
    /*! Wrapping context (key set) */
    ::evp_cipher_ctx_st* _wrap;

    /*! Unwrapping context (key set) */
    ::evp_cipher_ctx_st* _unwrap;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref KeyWrapContext constructor
     *
     * \param cipher the OpenSSL cipher name
     * \param key the wrapping key
     *
     * \throw CryptoError unknown cipher, unexpected key size, or OpenSSL failure
     */
    KeyWrapContext(const char* cipher, std::span<const std::byte> key);

    /*!
     * \ref KeyWrapContext move constructor: the moved object can only be destroyed or assigned
     *
     * \param other the object to move
     */
    KeyWrapContext(KeyWrapContext&& other) noexcept;

    /*! Not copyable */
    KeyWrapContext(const KeyWrapContext&) = delete;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref KeyWrapContext destructor
     */
    ~KeyWrapContext() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Move assignment: the moved object can only be destroyed or assigned
     *
     * \param other the object to move
     *
     * \return \c this
     */
    KeyWrapContext& operator=(KeyWrapContext&& other) noexcept;

    /*! Not copyable */
    KeyWrapContext& operator=(const KeyWrapContext&) = delete;

    /*!
     * Wrap a key
     *
     * \param key the key to wrap
     * \param wrapped the wrapped key (size of the key, rounded up to a multiple of 8, and 8 bytes)
     *
     * \throw CryptoError OpenSSL failure
     */
    void wrap(std::span<const std::byte> key, std::span<std::byte> wrapped);

    /*!
     * Check and unwrap a key
     *
     * \param wrapped the wrapped key
     * \param key the buffer where the key is written (at least the size of the wrapped key: OpenSSL can erase as many
     *            bytes when the integrity check fails)
     *
     * \return the size of the key, nothing when the integrity check fails
     *
     * \throw CryptoError buffer too small, or OpenSSL failure
     */
    std::optional<std::size_t> unwrap(std::span<const std::byte> wrapped, std::span<std::byte> key);
    // Methods -

  };

  /*!
   * HKDF ( \c EVP_KDF )
   *
   * \param digest the OpenSSL hash function name
   * \param key the input key material
   * \param salt the salt (none when empty)
   * \param info the context (none when empty)
   * \param output the derived bytes
   *
   * \throw CryptoError OpenSSL failure (output too large)
   *
   * \since 0.3
   */
  ANCH_CRYPTO_EXPORT void hkdf(const char* digest,
				       std::span<const std::byte> key,
				       std::span<const std::byte> salt,
				       std::span<const std::byte> info,
				       std::span<std::byte> output);

  /*!
   * Random bytes ( \c RAND_bytes )
   *
   * \param output the bytes to fill
   *
   * \throw CryptoError the generator failed
   *
   * \since 0.3
   */
  ANCH_CRYPTO_EXPORT void randomBytes(std::span<std::byte> output);

  /*!
   * \brief Digest of a hash function
   *
   * \since 0.3
   */
  template<typename A>
  requires Named<A> && anch::crypto::HashAlgorithm<A>
  class DigestOf: public DigestContext {
  public:
    /*! \ref DigestOf constructor */
    DigestOf(): DigestContext(Name<A>::value, A::size) {}
  };

  /*!
   * \brief HMAC with a hash function
   *
   * \since 0.3
   */
  template<typename A>
  requires anch::crypto::HmacAlgorithm<A> && Named<typename A::Hash>
  class HmacOf: public HmacContext {
  public:
    /*!
     * \ref HmacOf constructor
     *
     * \param key the key
     */
    explicit HmacOf(std::span<const std::byte> key): HmacContext(Name<typename A::Hash>::value, A::size, key) {}
  };

  /*!
   * \brief AEAD cipher
   *
   * \since 0.3
   */
  template<typename A>
  requires Named<A> && anch::crypto::AeadAlgorithm<A>
  class AeadOf: public AeadContext {
  public:
    /*!
     * \ref AeadOf constructor
     *
     * \param key the key
     */
    explicit AeadOf(std::span<const std::byte> key): AeadContext(Name<A>::value, A::nonceSize, key) {}
  };

  /*!
   * \brief Key wrap cipher
   *
   * \since 0.6
   */
  template<typename A>
  requires Named<A> && anch::crypto::KeyWrapAlgorithm<A>
  class KeyWrapOf: public KeyWrapContext {
  public:
    /*!
     * \ref KeyWrapOf constructor
     *
     * \param key the wrapping key
     */
    explicit KeyWrapOf(std::span<const std::byte> key): KeyWrapContext(Name<A>::value, key) {}
  };

  /*!
   * \brief HKDF with a hash function
   *
   * \since 0.3
   */
  template<typename A>
  requires anch::crypto::HkdfAlgorithm<A> && Named<typename A::Hash>
  struct HkdfOf {
    /*!
     * Derive bytes
     *
     * \param key the input key material
     * \param salt the salt
     * \param info the context
     * \param output the derived bytes
     */
    static void derive(std::span<const std::byte> key,
		       std::span<const std::byte> salt,
		       std::span<const std::byte> info,
		       std::span<std::byte> output) {
      anch::crypto::openssl::hkdf(Name<typename A::Hash>::value, key, salt, info, output);
    }
  };

  /*!
   * \brief Parameters of the signature algorithms of the OpenSSL backend: specialized for each algorithm
   *
   * \since 0.5
   */
  template<typename A>
  struct SignatureOf;

  /*! RSASSA-PKCS1-v1_5 */
  template<typename H>
  requires Named<H>
  struct SignatureOf<anch::crypto::RsaPkcs1<H>> {
    /*! Algorithm parameters */
    static constexpr SignatureParameters parameters = {Name<H>::value, RsaPadding::PKCS1, 0};
  };

  /*! RSASSA-PSS */
  template<typename H>
  requires Named<H>
  struct SignatureOf<anch::crypto::RsaPss<H>> {
    /*! Algorithm parameters */
    static constexpr SignatureParameters parameters = {Name<H>::value, RsaPadding::PSS, 0};
  };

  /*! ECDSA */
  template<typename C, typename H>
  requires Named<H>
  struct SignatureOf<anch::crypto::Ecdsa<C, H>> {
    /*! Algorithm parameters */
    static constexpr SignatureParameters parameters = {Name<H>::value, RsaPadding::NONE, C::size};
  };

  /*! Ed25519 */
  template<>
  struct SignatureOf<anch::crypto::Ed25519> {
    /*! Algorithm parameters */
    static constexpr SignatureParameters parameters = {nullptr, RsaPadding::NONE, 0};
  };

  /*!
   * \brief Signature algorithm of the OpenSSL backend
   *
   * \since 0.5
   */
  template<typename A>
  concept SignatureNamed = requires { { SignatureOf<A>::parameters } -> std::convertible_to<SignatureParameters>; };

  /*!
   * \brief Signature with an algorithm
   *
   * \since 0.5
   */
  template<typename A>
  requires SignatureNamed<A>
  struct SignerOf {
    /*!
     * Sign data
     *
     * \param key the private key
     * \param data the data
     *
     * \return the signature
     */
    static std::vector<std::byte> sign(const PrivateKey& key, std::span<const std::byte> data) {
      return anch::crypto::openssl::sign(key, SignatureOf<A>::parameters, data);
    }

    /*!
     * Verify a signature
     *
     * \param key the public key
     * \param data the data
     * \param signature the signature
     *
     * \return \c true when the signature is the signature of the data
     */
    static bool verify(const PublicKey& key, std::span<const std::byte> data, std::span<const std::byte> signature) {
      return anch::crypto::openssl::verify(key, SignatureOf<A>::parameters, data, signature);
    }
  };

}  // anch::crypto::openssl

namespace anch::crypto {

  /*!
   * \brief OpenSSL backend (OpenSSL >= 3.0)
   *
   * Hash functions ( \ref Md5 , \ref Sha1 , SHA-2, SHA-3), \ref Hmac , \ref Hkdf , \ref Aes128Gcm , \ref Aes256Gcm ,
   * \ref ChaCha20Poly1305 , random bytes, asymmetric keys (RSA, NIST curves, Ed25519) and signatures
   * ( \ref RsaPkcs1 , \ref RsaPss , \ref Ecdsa , \ref Ed25519 ). Algorithms are fetched once from the default library context (OpenSSL
   * configuration and providers apply).
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  struct OpenSSL {

    /*! Digest */
    template<typename A>
    requires openssl::Named<A> && HashAlgorithm<A>
    using Digest = openssl::DigestOf<A>;

    /*! Message authentication code */
    template<typename A>
    requires HmacAlgorithm<A> && openssl::Named<typename A::Hash>
    using Mac = openssl::HmacOf<A>;

    /*! Authenticated encryption */
    template<typename A>
    requires openssl::Named<A> && AeadAlgorithm<A>
    using Aead = openssl::AeadOf<A>;

    /*! Key wrap */
    template<typename A>
    requires openssl::Named<A> && KeyWrapAlgorithm<A>
    using KeyWrap = openssl::KeyWrapOf<A>;

    /*! Key derivation */
    template<typename A>
    requires HkdfAlgorithm<A> && openssl::Named<typename A::Hash>
    using Kdf = openssl::HkdfOf<A>;

    /*!
     * Random bytes
     *
     * \param output the bytes to fill
     */
    static void random(std::span<std::byte> output) {
      anch::crypto::openssl::randomBytes(output);
    }

    /*! Public key */
    using PublicKey = openssl::PublicKey;

    /*! Private key */
    using PrivateKey = openssl::PrivateKey;

    /*! Signature */
    template<typename A>
    requires SignatureAlgorithm<A> && openssl::SignatureNamed<A>
    using Signature = openssl::SignerOf<A>;

  };

}  // anch::crypto

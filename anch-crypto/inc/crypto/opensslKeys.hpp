/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2026 Vincent Lachenal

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

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "crypto/algorithms.hpp"

// OpenSSL key type (declared to not include OpenSSL headers)
struct evp_pkey_st;


namespace anch::crypto::openssl {

  /*!
   * \brief OpenSSL asymmetric key ( \c EVP_PKEY ): base of \ref PublicKey and \ref PrivateKey
   *
   * A copy shares the key (reference counter): the key is never duplicated. A key is only read after its
   * construction: it can be used by several threads.
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_CRYPTO_EXPORT Key {

    // Attributes +
  private:
    /*! OpenSSL key */
    ::evp_pkey_st* _key;

    /*! Key type */
    anch::crypto::KeyType _type;
    // Attributes -

    // Constructors +
  protected:
    /*!
     * \ref Key constructor
     *
     * \param key the OpenSSL key (owned ; freed when the type is not supported)
     *
     * \throw std::invalid_argument unsupported key type
     */
    explicit Key(::evp_pkey_st* key);

  public:
    /*!
     * \ref Key copy constructor: the key is shared
     *
     * \param other the key to copy
     */
    Key(const Key& other) noexcept;

    /*!
     * \ref Key move constructor: the moved key can only be destroyed or assigned
     *
     * \param other the key to move
     */
    Key(Key&& other) noexcept;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref Key destructor
     */
    ~Key() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Copy assignment: the key is shared
     *
     * \param other the key to copy
     *
     * \return \c this
     */
    Key& operator=(const Key& other) noexcept;

    /*!
     * Move assignment: the moved key can only be destroyed or assigned
     *
     * \param other the key to move
     *
     * \return \c this
     */
    Key& operator=(Key&& other) noexcept;

    /*!
     * Key type getter
     *
     * \return the key type
     */
    anch::crypto::KeyType type() const noexcept;

    /*!
     * Key size getter
     *
     * \return the key size in bits (RSA modulus, curve order)
     */
    std::size_t bits() const noexcept;

    /*!
     * OpenSSL key getter
     *
     * \return the OpenSSL key
     *
     * \throw std::invalid_argument moved key
     */
    ::evp_pkey_st* handle() const;
    // Methods -

  };

  /*!
   * \brief OpenSSL public key
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_CRYPTO_EXPORT PublicKey: public Key {

    // Constructors +
  public:
    /*!
     * \ref PublicKey constructor
     *
     * \param key the OpenSSL key (owned ; freed when the type is not supported)
     *
     * \throw std::invalid_argument unsupported key type
     */
    explicit PublicKey(::evp_pkey_st* key);
    // Constructors -

    // Methods +
  public:
    /*!
     * Read a PEM public key ( \c SubjectPublicKeyInfo : \c BEGIN \c PUBLIC \c KEY )
     *
     * \param pem the PEM text
     *
     * \return the key
     *
     * \throw std::invalid_argument invalid or unsupported key
     */
    static PublicKey fromPem(std::string_view pem);

    /*!
     * Read a DER public key ( \c SubjectPublicKeyInfo )
     *
     * \param der the DER bytes
     *
     * \return the key
     *
     * \throw std::invalid_argument invalid or unsupported key
     */
    static PublicKey fromDer(std::span<const std::byte> der);

    /*!
     * RSA public key of its components (big endian unsigned integers)
     *
     * \param modulus the modulus ( \c n )
     * \param exponent the public exponent ( \c e )
     *
     * \return the key
     *
     * \throw std::invalid_argument invalid key
     */
    static PublicKey fromRsa(std::span<const std::byte> modulus, std::span<const std::byte> exponent);

    /*!
     * Elliptic curve public key of the coordinates of its point (big endian, size of a coordinate of the curve)
     *
     * \param curve the curve ( \c P256 , \c P384 or \c P521 )
     * \param x the \c x coordinate
     * \param y the \c y coordinate
     *
     * \return the key
     *
     * \throw std::invalid_argument not a curve, wrong coordinate size or point not on the curve
     */
    static PublicKey fromEc(anch::crypto::KeyType curve, std::span<const std::byte> x, std::span<const std::byte> y);

    /*!
     * Ed25519 public key of its 32 bytes
     *
     * \param bytes the key bytes
     *
     * \return the key
     *
     * \throw std::invalid_argument wrong size
     */
    static PublicKey fromEd25519(std::span<const std::byte> bytes);

    /*!
     * PEM form ( \c SubjectPublicKeyInfo )
     *
     * \return the PEM text
     */
    std::string toPem() const;

    /*!
     * DER form ( \c SubjectPublicKeyInfo )
     *
     * \return the DER bytes
     */
    std::vector<std::byte> toDer() const;

    /*!
     * RSA modulus
     *
     * \return the modulus (big endian, without leading zero)
     *
     * \throw std::invalid_argument not an RSA key
     */
    std::vector<std::byte> rsaModulus() const;

    /*!
     * RSA public exponent
     *
     * \return the exponent (big endian, without leading zero)
     *
     * \throw std::invalid_argument not an RSA key
     */
    std::vector<std::byte> rsaExponent() const;

    /*!
     * Elliptic curve point \c x coordinate
     *
     * \return the coordinate (big endian, size of a coordinate of the curve)
     *
     * \throw std::invalid_argument not an elliptic curve key
     */
    std::vector<std::byte> ecX() const;

    /*!
     * Elliptic curve point \c y coordinate
     *
     * \return the coordinate (big endian, size of a coordinate of the curve)
     *
     * \throw std::invalid_argument not an elliptic curve key
     */
    std::vector<std::byte> ecY() const;

    /*!
     * Ed25519 key bytes
     *
     * \return the 32 bytes of the key
     *
     * \throw std::invalid_argument not an Ed25519 key
     */
    std::vector<std::byte> ed25519() const;
    // Methods -

  };

  /*!
   * \brief OpenSSL private key
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_CRYPTO_EXPORT PrivateKey: public Key {

    // Constructors +
  public:
    /*!
     * \ref PrivateKey constructor
     *
     * \param key the OpenSSL key (owned ; freed when the type is not supported)
     *
     * \throw std::invalid_argument unsupported key type
     */
    explicit PrivateKey(::evp_pkey_st* key);
    // Constructors -

    // Methods +
  public:
    /*!
     * Read a PEM private key (PKCS#8, encrypted or not, or traditional form)
     *
     * \param pem the PEM text
     * \param password the password of an encrypted key (empty: the key is not encrypted)
     *
     * \return the key
     *
     * \throw std::invalid_argument invalid or unsupported key, wrong password
     */
    static PrivateKey fromPem(std::string_view pem, std::string_view password);

    /*!
     * Read a DER private key (PKCS#8, not encrypted)
     *
     * \param der the DER bytes
     *
     * \return the key
     *
     * \throw std::invalid_argument invalid or unsupported key
     */
    static PrivateKey fromDer(std::span<const std::byte> der);

    /*!
     * Generate a key
     *
     * \param type the key type
     * \param bits the RSA modulus size (>= 2048, ignored by other types)
     *
     * \return the key
     *
     * \throw std::invalid_argument RSA modulus too small
     * \throw CryptoError OpenSSL failure
     */
    static PrivateKey generate(anch::crypto::KeyType type, std::size_t bits);

    /*!
     * Public key of the private key
     *
     * \return the public key
     */
    PublicKey publicKey() const;

    /*!
     * PEM form (PKCS#8, not encrypted): the text contains the secret key and is not erased
     *
     * \return the PEM text
     */
    std::string toPem() const;
    // Methods -

  };

  /*!
   * \brief Padding of RSA signatures
   *
   * \since 0.5
   */
  enum class RsaPadding {
    /*! Not an RSA signature */
    NONE,
    /*! RSASSA-PKCS1-v1_5 */
    PKCS1,
    /*! RSASSA-PSS (salt of the hash size, MGF1 with the hash function) */
    PSS,
  };

  /*!
   * \brief Parameters of a signature algorithm
   *
   * \since 0.5
   */
  struct SignatureParameters {
    /*! OpenSSL hash function name ( \c nullptr for Ed25519) */
    const char* digest;
    /*! RSA padding */
    RsaPadding padding;
    /*! ECDSA coordinate size: signatures are \c r||s (0: not ECDSA) */
    std::size_t ecSize;
  };

  /*!
   * Sign data ( \c EVP_DigestSign )
   *
   * \param key the private key
   * \param parameters the algorithm parameters
   * \param data the data
   *
   * \return the signature
   *
   * \throw CryptoError OpenSSL failure
   *
   * \since 0.5
   */
  ANCH_CRYPTO_EXPORT std::vector<std::byte> sign(const PrivateKey& key,
						 const SignatureParameters& parameters,
						 std::span<const std::byte> data);

  /*!
   * Verify a signature ( \c EVP_DigestVerify )
   *
   * \param key the public key
   * \param parameters the algorithm parameters
   * \param data the data
   * \param signature the signature
   *
   * \return \c true when the signature is the signature of the data
   *
   * \throw CryptoError OpenSSL failure
   *
   * \since 0.5
   */
  ANCH_CRYPTO_EXPORT bool verify(const PublicKey& key,
				 const SignatureParameters& parameters,
				 std::span<const std::byte> data,
				 std::span<const std::byte> signature);

}  // anch::crypto::openssl

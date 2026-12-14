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

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "crypto/algorithms.hpp"
#include "crypto/backend.hpp"
#include "crypto/openssl.hpp"


namespace anch::crypto {

  /*!
   * \brief Public key of an asymmetric algorithm: RSA, elliptic curve (NIST P-256, P-384, P-521) or Ed25519
   *
   * Read from its PEM or DER form ( \c SubjectPublicKeyInfo ) or from its components (JWK, RFC 7517). Imported keys
   * are checked (point on the curve, RSA modulus). A copy shares the key: it is never duplicated. A key can be used
   * by several threads.
   * \snippet{trimleft} anch-crypto/examples/api.cpp signature
   *
   * \tparam B the backend ( \ref OpenSSL by default)
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  template<typename B = DefaultBackend>
  requires KeyBackend<B>
  class PublicKey {

    // Attributes +
  private:
    /*! Backend key */
    typename B::PublicKey _impl;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref PublicKey constructor
     *
     * \param impl the backend key
     */
    explicit PublicKey(typename B::PublicKey impl);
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
     * RSA public key of its components (big endian unsigned integers: \c n and \c e of a JWK)
     *
     * \param modulus the modulus
     * \param exponent the public exponent
     *
     * \return the key
     *
     * \throw std::invalid_argument invalid key
     */
    static PublicKey fromRsa(std::span<const std::byte> modulus, std::span<const std::byte> exponent);

    /*!
     * Elliptic curve public key of the coordinates of its point (big endian, size of a coordinate of the curve:
     * \c x and \c y of a JWK)
     *
     * \param curve the curve ( \ref KeyType::P256 , \ref KeyType::P384 or \ref KeyType::P521 )
     * \param x the \c x coordinate
     * \param y the \c y coordinate
     *
     * \return the key
     *
     * \throw std::invalid_argument not a curve, wrong coordinate size or point not on the curve
     */
    static PublicKey fromEc(KeyType curve, std::span<const std::byte> x, std::span<const std::byte> y);

    /*!
     * Ed25519 public key of its 32 bytes ( \c x of a JWK)
     *
     * \param bytes the key bytes
     *
     * \return the key
     *
     * \throw std::invalid_argument wrong size
     */
    static PublicKey fromEd25519(std::span<const std::byte> bytes);

    /*!
     * Key type getter
     *
     * \return the key type
     */
    KeyType type() const noexcept;

    /*!
     * Key size getter
     *
     * \return the key size in bits (RSA modulus, curve order)
     */
    std::size_t bits() const noexcept;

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
     * RSA modulus ( \c n of a JWK)
     *
     * \return the modulus (big endian, without leading zero)
     *
     * \throw std::invalid_argument not an RSA key
     */
    std::vector<std::byte> rsaModulus() const;

    /*!
     * RSA public exponent ( \c e of a JWK)
     *
     * \return the exponent (big endian, without leading zero)
     *
     * \throw std::invalid_argument not an RSA key
     */
    std::vector<std::byte> rsaExponent() const;

    /*!
     * Elliptic curve point \c x coordinate ( \c x of a JWK)
     *
     * \return the coordinate (big endian, size of a coordinate of the curve)
     *
     * \throw std::invalid_argument not an elliptic curve key
     */
    std::vector<std::byte> ecX() const;

    /*!
     * Elliptic curve point \c y coordinate ( \c y of a JWK)
     *
     * \return the coordinate (big endian, size of a coordinate of the curve)
     *
     * \throw std::invalid_argument not an elliptic curve key
     */
    std::vector<std::byte> ecY() const;

    /*!
     * Ed25519 key bytes ( \c x of a JWK)
     *
     * \return the 32 bytes of the key
     *
     * \throw std::invalid_argument not an Ed25519 key
     */
    std::vector<std::byte> ed25519() const;

    /*!
     * Backend key getter
     *
     * \return the backend key
     */
    const typename B::PublicKey& backend() const noexcept;
    // Methods -

  };

  /*!
   * \brief Private key of an asymmetric algorithm: RSA, elliptic curve (NIST P-256, P-384, P-521) or Ed25519
   *
   * Read from its PEM or DER form, or generated. A copy shares the key: it is never duplicated (the backend erases
   * it when the last copy is destroyed). A key can be used by several threads.
   *
   * \tparam B the backend ( \ref OpenSSL by default)
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  template<typename B = DefaultBackend>
  requires KeyBackend<B>
  class PrivateKey {

    // Attributes +
  private:
    /*! Backend key */
    typename B::PrivateKey _impl;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref PrivateKey constructor
     *
     * \param impl the backend key
     */
    explicit PrivateKey(typename B::PrivateKey impl);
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
    static PrivateKey fromPem(std::string_view pem, std::string_view password = {});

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
     * \throw CryptoError the backend failed
     */
    static PrivateKey generate(KeyType type, std::size_t bits = 3072);

    /*!
     * Key type getter
     *
     * \return the key type
     */
    KeyType type() const noexcept;

    /*!
     * Key size getter
     *
     * \return the key size in bits (RSA modulus, curve order)
     */
    std::size_t bits() const noexcept;

    /*!
     * Public key of the private key
     *
     * \return the public key
     */
    PublicKey<B> publicKey() const;

    /*!
     * PEM form (PKCS#8, not encrypted): the text contains the secret key and is not erased
     *
     * \return the PEM text
     */
    std::string toPem() const;

    /*!
     * Backend key getter
     *
     * \return the backend key
     */
    const typename B::PrivateKey& backend() const noexcept;
    // Methods -

  };

}  // anch::crypto

#include "crypto/impl/keys.hpp"

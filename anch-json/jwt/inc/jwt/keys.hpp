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

#include "anch-json-jwt-export.hpp"

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "crypto/keys.hpp"
#include "crypto/secretKey.hpp"
#include "jwt/algorithm.hpp"


namespace anch::jwt {

  /*!
   * \brief Key which verifies token signatures, bound to one algorithm
   *
   * A token is verified only with keys of its algorithm ( \c alg ): an RSA public key bound to \c RS256 can not be
   * used as an HMAC secret ( \c HS256 ), nor a key of \c ES256 for \c none . Keys are checked when they are created:
   * HMAC secrets have at least the size of the hash (RFC 7518 section 3.2), RSA keys have at least 2048 bits and
   * elliptic curve keys are on the curve of the algorithm. A key is copyable and can be used by several threads.
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_JSON_JWT_EXPORT VerificationKey {

    // Attributes +
  private:
    /*! Algorithm */
    anch::jwt::Algorithm _algorithm;

    /*! Key identifier */
    std::optional<std::string> _id;

    /*! HMAC secret */
    std::shared_ptr<const anch::crypto::SecretKey> _secret;

    /*! Public key */
    std::optional<anch::crypto::PublicKey<>> _publicKey;
    // Attributes -

    // Constructors +
  private:
    /*!
     * \ref VerificationKey constructor
     *
     * \param algorithm the algorithm
     * \param id the key identifier
     */
    VerificationKey(anch::jwt::Algorithm algorithm, std::optional<std::string> id);
    // Constructors -

    // Methods +
  public:
    /*!
     * HMAC secret ( \c HS256 , \c HS384 , \c HS512 )
     *
     * \param algorithm the algorithm
     * \param secret the secret (shared with the signing key of the issuer)
     * \param id the key identifier ( \c kid )
     *
     * \return the key
     *
     * \throw std::invalid_argument not an HMAC algorithm, null secret or secret smaller than the hash
     */
    static VerificationKey hmac(anch::jwt::Algorithm algorithm,
				std::shared_ptr<const anch::crypto::SecretKey> secret,
				std::optional<std::string> id = std::nullopt);

    /*!
     * Public key ( \c RS* , \c PS* , \c ES* , \c EdDSA )
     *
     * \param algorithm the algorithm
     * \param key the public key
     * \param id the key identifier ( \c kid )
     *
     * \return the key
     *
     * \throw std::invalid_argument HMAC algorithm, or key which is not a key of the algorithm
     */
    static VerificationKey asymmetric(anch::jwt::Algorithm algorithm,
				      anch::crypto::PublicKey<> key,
				      std::optional<std::string> id = std::nullopt);

    /*!
     * Verify a signature
     *
     * \param data the signed data
     * \param signature the signature
     *
     * \return \c true when the signature is valid
     */
    bool verify(std::string_view data, std::span<const std::byte> signature) const;

    /*!
     * Algorithm getter
     *
     * \return the algorithm
     */
    anch::jwt::Algorithm getAlgorithm() const noexcept;

    /*!
     * Key identifier getter
     *
     * \return the key identifier ( \c kid )
     */
    const std::optional<std::string>& getId() const noexcept;

    /*!
     * Public key getter
     *
     * \return the public key, \c nullptr for an HMAC secret
     */
    const anch::crypto::PublicKey<>* getPublicKey() const noexcept;
    // Methods -

  };

  /*!
   * \brief Key which signs tokens, bound to one algorithm
   *
   * Keys are checked as \ref VerificationKey . A key is copyable and can be used by several threads.
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_JSON_JWT_EXPORT SigningKey {

    // Attributes +
  private:
    /*! Algorithm */
    anch::jwt::Algorithm _algorithm;

    /*! Key identifier */
    std::optional<std::string> _id;

    /*! HMAC secret */
    std::shared_ptr<const anch::crypto::SecretKey> _secret;

    /*! Private key */
    std::optional<anch::crypto::PrivateKey<>> _privateKey;
    // Attributes -

    // Constructors +
  private:
    /*!
     * \ref SigningKey constructor
     *
     * \param algorithm the algorithm
     * \param id the key identifier
     */
    SigningKey(anch::jwt::Algorithm algorithm, std::optional<std::string> id);
    // Constructors -

    // Methods +
  public:
    /*!
     * HMAC secret ( \c HS256 , \c HS384 , \c HS512 )
     *
     * \param algorithm the algorithm
     * \param secret the secret
     * \param id the key identifier ( \c kid )
     *
     * \return the key
     *
     * \throw std::invalid_argument not an HMAC algorithm, null secret or secret smaller than the hash
     */
    static SigningKey hmac(anch::jwt::Algorithm algorithm,
			   std::shared_ptr<const anch::crypto::SecretKey> secret,
			   std::optional<std::string> id = std::nullopt);

    /*!
     * Private key ( \c RS* , \c PS* , \c ES* , \c EdDSA )
     *
     * \param algorithm the algorithm
     * \param key the private key
     * \param id the key identifier ( \c kid )
     *
     * \return the key
     *
     * \throw std::invalid_argument HMAC algorithm, or key which is not a key of the algorithm
     */
    static SigningKey asymmetric(anch::jwt::Algorithm algorithm,
				 anch::crypto::PrivateKey<> key,
				 std::optional<std::string> id = std::nullopt);

    /*!
     * Sign data
     *
     * \param data the data
     *
     * \return the signature
     *
     * \throw anch::crypto::CryptoError the backend failed
     */
    std::vector<std::byte> sign(std::string_view data) const;

    /*!
     * Key which verifies the signatures of this key (same algorithm and identifier)
     *
     * \return the verification key
     */
    VerificationKey verificationKey() const;

    /*!
     * Algorithm getter
     *
     * \return the algorithm
     */
    anch::jwt::Algorithm getAlgorithm() const noexcept;

    /*!
     * Key identifier getter
     *
     * \return the key identifier ( \c kid )
     */
    const std::optional<std::string>& getId() const noexcept;
    // Methods -

  };

}  // anch::jwt

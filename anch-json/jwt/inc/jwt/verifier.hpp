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

#include <chrono>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "jwt/claims.hpp"
#include "jwt/error.hpp"
#include "jwt/keySet.hpp"
#include "jwt/keys.hpp"


namespace anch::jwt {

  /*!
   * \brief Checks of \ref Verifier
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct ANCH_JSON_JWT_EXPORT VerifierOptions {
    /*! Expected issuer ( \c iss ): not checked when empty */
    std::optional<std::string> issuer = std::nullopt;
    /*! Expected audiences: the \c aud claim has to contain one of them ; not checked when empty */
    std::vector<std::string> audiences = {};
    /*! Clock skew tolerated on \c exp and \c nbf */
    std::chrono::seconds leeway = std::chrono::seconds(60);
    /*! Tokens without expiration time ( \c exp ) are refused */
    bool requireExpiration = true;
    /*! Maximum token size in characters, checked before decoding */
    std::size_t maxSize = 8192;
    /*! Clock ( \c std::chrono::system_clock::now when empty) */
    std::function<std::chrono::system_clock::time_point()> clock = {};
  };

  /*!
   * \brief Token verified by \ref Verifier::check : header, registered claims and JSON payload
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct ANCH_JSON_JWT_EXPORT Verified {
    /*! Header */
    anch::jwt::Header header;
    /*! Registered claims */
    anch::jwt::Claims claims;
    /*! JSON payload (claims set) */
    std::string payload;
  };

  /*!
   * \brief JWT verifier: JWS compact serialization signed by one of its keys
   *
   * Checks, in order: size, form ( \c header.payload.signature , base64url without padding), header (no \c crit ),
   * algorithm (not \c none , algorithm of a key: of the key named by \c kid when the token has one), signature, then
   * claims ( \c exp , \c nbf , \c iss , \c aud ). The payload is decoded only when the signature is valid. A verifier
   * can be used by several threads.
   * \snippet{trimleft} anch-json/jwt/examples/jwt.cpp verify
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_JSON_JWT_EXPORT Verifier {

    // Attributes +
  private:
    /*! Keys */
    std::shared_ptr<const anch::jwt::KeySet> _keys;

    /*! Options */
    anch::jwt::VerifierOptions _options;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Verifier constructor
     *
     * \param keys the keys
     * \param options the checks
     *
     * \throw std::invalid_argument no key
     */
    explicit Verifier(std::vector<anch::jwt::VerificationKey> keys,
		      anch::jwt::VerifierOptions options = anch::jwt::VerifierOptions());

    /*!
     * \ref Verifier constructor with a key set (shared by the copies of the verifier): remote JWK set with cache and
     * rotation ( \ref RemoteKeySet ), ...
     *
     * \param keys the key set
     * \param options the checks
     *
     * \throw std::invalid_argument no key set
     *
     * \since 0.5
     */
    explicit Verifier(std::shared_ptr<const anch::jwt::KeySet> keys,
		      anch::jwt::VerifierOptions options = anch::jwt::VerifierOptions());
    // Constructors -

    // Methods +
  public:
    /*!
     * Verify a token and read its claims
     *
     * \tparam T the custom claims (described by an \c anch::Mapping specialization)
     *
     * \param token the token
     *
     * \return the token
     *
     * \throw JwtError refused token
     */
    template<typename T = anch::jwt::Empty>
    anch::jwt::Jwt<T> verify(std::string_view token) const;

    /*!
     * Verify a token and read its registered claims (custom claims are in the JSON payload)
     *
     * \param token the token
     *
     * \return the verified token
     *
     * \throw JwtError refused token
     */
    anch::jwt::Verified check(std::string_view token) const;
    // Methods -

  };

}  // anch::jwt

#include "jwt/impl/verifier.hpp"

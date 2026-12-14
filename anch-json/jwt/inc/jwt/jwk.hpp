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

#include <string>
#include <string_view>
#include <vector>

#include "jwt/keys.hpp"


namespace anch::jwt {

  /*!
   * Read a JSON Web Key (RFC 7517): RSA ( \c n , \c e ), EC on P-256, P-384 and P-521 ( \c crv , \c x , \c y ), OKP
   * Ed25519 ( \c crv , \c x ) public keys and \c oct secrets ( \c k )
   *
   * The key is bound to its \c alg ; without \c alg , to \c RS256 (RSA), the algorithm of its curve (EC: \c ES256 ,
   * \c ES384 , \c ES512 ), \c EdDSA (Ed25519) or \c HS256 ( \c oct ). Its \c kid is its identifier.
   *
   * \param json the JWK JSON object
   *
   * \return the key
   *
   * \throw std::invalid_argument invalid JSON, unsupported key, key for encryption ( \c use is \c enc ) or invalid
   *        key
   *
   * \since 0.5
   */
  ANCH_JSON_JWT_EXPORT VerificationKey readJwk(std::string_view json);

  /*!
   * Read a JWK set ( \c {"keys":[...]} ) of an identity provider ( \c jwks_uri )
   *
   * Keys which can not be used are ignored (RFC 7517 section 5): keys which are not supported (type, curve,
   * algorithm), keys for encryption ( \c use is \c enc ) and keys refused by \ref readJwk (invalid or too small
   * keys). The other keys of the set stay usable.
   *
   * \param json the JWK set JSON object
   *
   * \return the keys
   *
   * \throw std::invalid_argument invalid JSON
   *
   * \since 0.5
   */
  ANCH_JSON_JWT_EXPORT std::vector<VerificationKey> readJwks(std::string_view json);

  /*!
   * Write a JWK set of public keys, to publish the keys of an issuer: \c kty , \c kid , \c use ( \c sig ), \c alg
   * and the public components of each key
   *
   * \param keys the keys
   *
   * \return the JWK set JSON object
   *
   * \throw std::invalid_argument HMAC secret (secrets are never published)
   *
   * \since 0.5
   */
  ANCH_JSON_JWT_EXPORT std::string writeJwks(const std::vector<VerificationKey>& keys);

}  // anch::jwt

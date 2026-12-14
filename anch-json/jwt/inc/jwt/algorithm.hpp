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

#include <optional>
#include <string_view>


namespace anch::jwt {

  /*!
   * \brief JWS signature algorithm (RFC 7518 section 3, RFC 8037)
   *
   * \c none is not an algorithm: unsigned tokens are always refused.
   *
   * \since 0.5
   */
  enum class Algorithm {
    /*! HMAC with SHA-256 */
    HS256,
    /*! HMAC with SHA-384 */
    HS384,
    /*! HMAC with SHA-512 */
    HS512,
    /*! RSASSA-PKCS1-v1_5 with SHA-256 */
    RS256,
    /*! RSASSA-PKCS1-v1_5 with SHA-384 */
    RS384,
    /*! RSASSA-PKCS1-v1_5 with SHA-512 */
    RS512,
    /*! RSASSA-PSS with SHA-256 */
    PS256,
    /*! RSASSA-PSS with SHA-384 */
    PS384,
    /*! RSASSA-PSS with SHA-512 */
    PS512,
    /*! ECDSA on P-256 with SHA-256 */
    ES256,
    /*! ECDSA on P-384 with SHA-384 */
    ES384,
    /*! ECDSA on P-521 with SHA-512 */
    ES512,
    /*! EdDSA with Ed25519 */
    EDDSA,
  };

  /*!
   * Name of an algorithm ( \c alg header parameter)
   *
   * \param algorithm the algorithm
   *
   * \return the name ( \c "HS256" , ..., \c "EdDSA" )
   *
   * \since 0.5
   */
  ANCH_JSON_JWT_EXPORT std::string_view name(Algorithm algorithm) noexcept;

  /*!
   * Algorithm of a name ( \c alg header parameter, case sensitive)
   *
   * \param name the name
   *
   * \return the algorithm, empty for an unknown name (and \c none )
   *
   * \since 0.5
   */
  ANCH_JSON_JWT_EXPORT std::optional<Algorithm> algorithmOf(std::string_view name) noexcept;

}  // anch::jwt

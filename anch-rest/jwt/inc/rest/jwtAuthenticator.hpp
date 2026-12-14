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

#include "anch-rest-jwt-export.hpp"

#include <string>
#include <string_view>

#include "jwt/verifier.hpp"
#include "rest/security.hpp"

namespace anch::rest {

  /*!
   * \brief Options of \ref JwtAuthenticator
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct JwtAuthenticatorOptions {
    /*! Protection space name ( \c realm of \c WWW-Authenticate ) */
    std::string realm = "api";

    /*! Roles claim: array of strings, or string of roles separated by spaces (OAuth 2.0 \c scope ) ; \c '.'
     *  separates the members of a nested claim ( \c realm_access.roles ) ; empty: no role */
    std::string rolesClaim = "roles";
  };

  /*!
   * \brief Bearer authentication with JSON Web Tokens (library anch-rest-jwt)
   *
   * Tokens are checked by an \ref anch::jwt::Verifier . The principal has the subject ( \c sub ) as name, the roles of
   * the roles claim and the verified token ( \ref anch::jwt::Verified ) as details: custom claims are read from its
   * payload. Refused tokens (signature, dates, issuer, audience, invalid roles claim) are answered with \c 401 and
   * \c error="invalid_token" .
   * \snippet{trimleft} anch-rest/examples/security.cpp jwt
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_REST_JWT_EXPORT JwtAuthenticator: public anch::rest::BearerAuthenticator {

    // Constructors +
  public:
    /*!
     * \ref JwtAuthenticator constructor
     *
     * \param verifier the JWT verifier
     * \param options the options
     *
     * \throw std::invalid_argument invalid realm or roles claim (empty member)
     */
    JwtAuthenticator(anch::jwt::Verifier verifier, const anch::rest::JwtAuthenticatorOptions& options = {});
    // Constructors -

  };

}  // anch::rest

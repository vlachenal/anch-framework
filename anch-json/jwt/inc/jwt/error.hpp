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

#include <stdexcept>
#include <string>


namespace anch::jwt {

  /*!
   * \brief Reason why a token is refused
   *
   * \since 0.5
   */
  enum class Reason {
    /*! Not a JWS compact serialization, invalid base64url or JSON, unsupported critical header parameter */
    MALFORMED,
    /*! Algorithm unknown, \c none , or not the algorithm of the keys */
    ALGORITHM,
    /*! Unknown key identifier ( \c kid ) */
    KEY,
    /*! Wrong signature */
    SIGNATURE,
    /*! Expired token ( \c exp ), or no expiration time when it is required */
    EXPIRED,
    /*! Token not valid yet ( \c nbf ) */
    NOT_YET_VALID,
    /*! Unexpected issuer ( \c iss ) */
    ISSUER,
    /*! Unexpected audience ( \c aud ) */
    AUDIENCE,
    /*! Claims of the wrong type, or custom claims which are not valid (constraints) */
    CLAIMS,
  };

  /*!
   * \brief Refused token
   *
   * The message gives the reason without the token content: it can be logged, it should not be sent to the client
   * (the reason is enough: \c invalid_token of RFC 6750).
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_JSON_JWT_EXPORT JwtError: public std::runtime_error {

    // Attributes +
  private:
    /*! Reason */
    Reason _reason;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref JwtError constructor
     *
     * \param reason the reason
     * \param message the error message
     */
    JwtError(Reason reason, const std::string& message);
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref JwtError destructor
     */
    ~JwtError() noexcept override;
    // Destructor -

    // Accessors +
  public:
    /*!
     * Reason getter
     *
     * \return the reason
     */
    Reason getReason() const noexcept;
    // Accessors -

  };

}  // anch::jwt

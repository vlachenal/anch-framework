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

#include "anch-rest-oauth2-export.hpp"

#include <stdexcept>
#include <string>

namespace anch::rest::oauth2 {

  /*!
   * \brief OAuth 2.0 error: request refused by the authorization server (RFC 6749 section 5.2), or invalid answer
   *
   * Its message never contains a token, a code or a secret.
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_REST_OAUTH2_EXPORT OAuth2Error: public std::runtime_error {

    // Attributes +
  private:
    /*! Error code */
    std::string _code;

    /*! Error description */
    std::string _description;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref OAuth2Error constructor
     *
     * \param code the error code of the server ( \c invalid_client , \c invalid_grant , ...), empty when the answer is
     *        not an OAuth 2.0 answer
     * \param description the description (control characters are replaced)
     */
    OAuth2Error(std::string code, std::string description);
    // Constructors -

    // Accessors +
  public:
    /*!
     * Error code getter
     *
     * \return the error code of the server, empty when its answer is not an OAuth 2.0 answer
     */
    const std::string& getCode() const noexcept;

    /*!
     * Description getter
     *
     * \return the description, can be empty
     */
    const std::string& getDescription() const noexcept;
    // Accessors -

  };

}  // anch::rest::oauth2

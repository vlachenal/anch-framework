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

#include "anch-rest-oidc-export.hpp"

#include <string>

#include "rest/httpException.hpp"

namespace anch::rest::oidc {

  /*!
   * \brief Reason of a failed login
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  enum class Reason {
    /*! The page to open after the login is not a path of the application ( \c 400 ) */
    RETURN_TO,
    /*! Unknown login: no cookie of this login in the browser, modified or expired cookie, other \c state ( \c 400 ):
     *  the user has to try again */
    STATE,
    /*! The provider refused the login ( \c 403 ): \ref OidcError::getCode , such as \c access_denied */
    REFUSED,
    /*! Invalid authorization answer: other issuer, no code, repeated parameter ( \c 400 ) */
    RESPONSE,
    /*! The code or the ID token is refused ( \c 403 ) */
    TOKEN,
    /*! The provider can not be reached or does not answer as expected ( \c 503 ) */
    UNAVAILABLE
  };

  /*!
   * \brief Failed login
   *
   * Not caught by the endpoint, it is answered with its status, its message and the removal of the login cookie. The
   * message is for the user ; the detail is for the logs. They never contain a token, a code or a secret.
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_REST_OIDC_EXPORT OidcError: public anch::rest::HttpException {

    // Attributes +
  private:
    /*! Reason */
    anch::rest::oidc::Reason _reason;

    /*! Detail */
    std::string _detail;

    /*! OAuth 2.0 error code */
    std::string _code;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref OidcError constructor
     *
     * \param reason the reason
     * \param detail the detail (control characters are replaced)
     * \param code the OAuth 2.0 error code of the provider
     */
    OidcError(anch::rest::oidc::Reason reason, std::string detail, std::string code = {});
    // Constructors -

    // Accessors +
  public:
    /*!
     * Reason getter
     *
     * \return the reason
     */
    anch::rest::oidc::Reason getReason() const noexcept;

    /*!
     * Detail getter
     *
     * \return the detail, for the logs: it can have texts of the provider
     */
    const std::string& getDetail() const noexcept;

    /*!
     * Error code getter
     *
     * \return the OAuth 2.0 error code of the provider, empty when it gave none
     */
    const std::string& getCode() const noexcept;
    // Accessors -

  };

}  // anch::rest::oidc

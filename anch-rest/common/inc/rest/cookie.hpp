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

#include "anch-rest-common-export.hpp"

#include <chrono>
#include <optional>
#include <string>

namespace anch::rest {

  /*!
   * \brief Requests of other sites which send a cookie ( \c SameSite attribute)
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  enum class SameSite {
    /*! Never sent by the requests of other sites, links included */
    STRICT,

    /*! Sent when the user comes from another site by a link or a redirection ( \c GET ) */
    LAX,

    /*! Always sent: the cookie has to be \c Secure */
    NONE
  };

  /*!
   * \brief Cookie set by a response ( \c Set-Cookie header, RFC 6265)
   *
   * The default attributes are the safe ones: a cookie over plain HTTP, or read by scripts, has to be asked for.
   * Values are not encoded: use base64url or percent encoding for other characters than the ones of a cookie.
   * \snippet{trimleft} anch-rest/examples/server.cpp set cookie
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct ANCH_REST_COMMON_EXPORT SetCookie {

    // Attributes +
    /*! Name. Browsers check the prefixes \c __Secure- ( \c Secure ) and \c __Host- ( \c Secure , path \c / , no
     *  domain): they refuse the cookie when its attributes do not match. */
    std::string name;

    /*! Value */
    std::string value = {};

    /*! Path: the cookie is sent to this path and the ones under it */
    std::string path = "/";

    /*! Domain: the cookie is also sent to its subdomains (empty: only to the host which sets it) */
    std::optional<std::string> domain = std::nullopt;

    /*! Lifetime (empty: until the browser is closed) */
    std::optional<std::chrono::seconds> maxAge = std::nullopt;

    /*! Sent over HTTPS only */
    bool secure = true;

    /*! Not readable by scripts */
    bool httpOnly = true;

    /*! Requests of other sites */
    anch::rest::SameSite sameSite = anch::rest::SameSite::LAX;
    // Attributes -

    // Methods +
    /*!
     * Cookie which removes this one from the browser: same name, path, domain and attributes, without value and
     * expired
     *
     * \return the cookie
     */
    SetCookie expired() const;

    /*!
     * Format the \c Set-Cookie header value
     *
     * \return the header value
     *
     * \throw std::invalid_argument invalid name, value, path, domain or lifetime, more than 4096 bytes (ignored by
     *        browsers), or attributes refused by browsers (name prefix, \c SameSite=None without \c Secure ). The
     *        message does not contain the value.
     */
    std::string format() const;
    // Methods -

  };

}  // anch::rest

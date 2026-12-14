/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2012 Vincent Lachenal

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

#include "anch-rest-client-export.hpp"

#include <functional>
#include <string>
#include <string_view>

#include "rest/filter.hpp"

namespace anch::rest {

  /*!
   * HTTP Basic authentication filter (RFC 7617): sets \c Authorization header.\n
   * User and password are sent in clear text (base64) with each request: use it over TLS only.
   *
   * \param user the user
   * \param password the password
   *
   * \return the filter
   *
   * \throw std::invalid_argument user with \c ':' or control characters, password with control characters (since
   *        0.5)
   *
   * \since 0.2
   */
  ANCH_REST_CLIENT_EXPORT anch::rest::Filter basicAuth(std::string_view user, std::string_view password);

  /*!
   * Bearer token authentication filter (RFC 6750): sets \c Authorization header
   *
   * \param token the token
   *
   * \return the filter
   *
   * \throw std::invalid_argument invalid token (RFC 6750 \c b64token , since 0.5)
   *
   * \since 0.2
   */
  ANCH_REST_CLIENT_EXPORT anch::rest::Filter bearerAuth(std::string_view token);

  /*!
   * Bearer token provider: called for each request (it caches and renews the token: OAuth 2.0 access token, signed
   * JWT, ...) ; it can be called by several threads at once when the client is shared.
   *
   * \since 0.5
   */
  using TokenProvider = std::function<std::string()>;

  /*!
   * Bearer token authentication filter (RFC 6750) with a token provider: sets \c Authorization header with the
   * token of the provider for each request.
   * \snippet{trimleft} anch-rest/examples/client.cpp bearer
   *
   * \param provider the token provider
   *
   * \return the filter
   *
   * \throw std::invalid_argument empty provider ; the filter throws \c std::invalid_argument for an invalid token
   *
   * \since 0.5
   */
  ANCH_REST_CLIENT_EXPORT anch::rest::Filter bearerAuth(anch::rest::TokenProvider provider);

  /*!
   * Authentication propagation filter: sets \c Authorization header with the Bearer token of the request being
   * served ( \ref Principal::token of \ref SecurityContext ), to keep the identity of the caller when a service calls
   * another one (it is sent to the services of the client: they have to trust the issuer and accept the audience of
   * the token).\n
   * Without token (anonymous request, other scheme, thread without principal), the token of \c fallback (credentials
   * of the service itself) is sent when it is not empty, otherwise the request is sent without \c Authorization .
   * Authentication is overridden by an \c Authorization header set before this filter: header of the call
   * ( \c Call::header ), default header of the client, or a previous filter ; a filter declared after this one replaces
   * it.
   * \snippet{trimleft} anch-rest/examples/client.cpp propagate
   *
   * \param fallback the token provider used without token to propagate (none by default)
   *
   * \return the filter
   *
   * \since 0.5
   */
  ANCH_REST_CLIENT_EXPORT anch::rest::Filter propagateAuth(anch::rest::TokenProvider fallback = {});

}

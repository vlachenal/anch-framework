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

#include <memory>
#include <string>

#include "jwt/keySet.hpp"
#include "rest/client.hpp"

namespace anch::rest {

  /*!
   * JWK set reader of an issuer ( \c jwks_uri of its OpenID Connect discovery document) for \ref anch::jwt::RemoteKeySet
   * (library anch-rest-jwt): \c GET of the JWK set with the client, \c max-age of the \c Cache-Control header as cache
   * duration ( \c no-cache and \c no-store : minimum duration).
   * \snippet{trimleft} anch-rest/examples/security.cpp jwks
   *
   * \param client the anch-rest client of the issuer (base URL, transport with timeouts and TLS verification) ; it is
   *        used by one thread at a time
   * \param path the JWK set path (relative to the base URL of the client)
   *
   * \return the reader: it throws \c anch::rest::HttpError for a status other than \c 200 , and the errors of the
   *         transport
   *
   * \throw std::invalid_argument null client
   *
   * \since 0.5
   */
  ANCH_REST_JWT_EXPORT anch::jwt::JwksFetcher jwksFetcher(std::shared_ptr<anch::rest::Client> client, std::string path);

}  // anch::rest

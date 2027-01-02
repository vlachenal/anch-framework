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

#include <chrono>
#include <functional>
#include <memory>
#include <string>

#include "rest/auth.hpp"
#include "rest/oauth2/tokenClient.hpp"

namespace anch::rest::oauth2 {

  /*!
   * \brief Options of the token providers
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct TokenProviderOptions {
    /*! Requested scopes, separated by spaces */
    std::string scopes = {};

    /*! Additional parameters of the token request ( \c audience , \c resource , ...) */
    anch::rest::oauth2::Parameters parameters = {};

    /*! The token is renewed this duration before its expiration (at most half of its lifetime) */
    std::chrono::seconds margin = std::chrono::seconds(30);

    /*! Lifetime of the tokens without \c expires_in */
    std::chrono::seconds defaultLifetime = std::chrono::minutes(5);

    /*! Duration between an attempt which failed and the next one: the calls which have no valid token raise the same
     *  error meanwhile, the server is not called. A token refused by a service less than this duration after its
     *  request is kept: a service which refuses every token does not make each call request another one. */
    std::chrono::seconds retryInterval = std::chrono::seconds(5);

    /*! Clock (tests), \c std::chrono::steady_clock by default */
    std::function<std::chrono::steady_clock::time_point()> clock = {};
  };

  /*!
   * Provider of the access token of a service (grant \c client_credentials ), for \ref anch::rest::bearerAuth and
   * \ref anch::rest::propagateAuth .
   *
   * The token is kept in memory and renewed before its expiration. The provider can be shared between threads: the
   * token is requested by one thread at a time ; during an early renewal, the other threads use the current token. When
   * the renewal fails, the current token is used until its expiration. A token refused by a service ( \c 401 ) is
   * renewed, and the filters send the request again (since 0.6).
   * \snippet{trimleft} anch-rest/examples/oidc/oidc.cpp provider
   *
   * \param client the token client
   * \param options the options
   *
   * \return the provider. Its method \c get throws \ref OAuth2Error or the errors of the transport when there is no
   *         valid token.
   *
   * \throw std::invalid_argument negative duration, or no default lifetime
   *
   * \since 0.5
   */
  ANCH_REST_OAUTH2_EXPORT std::shared_ptr<anch::rest::RenewableToken>
  clientCredentialsProvider(TokenClient client, TokenProviderOptions options = {});

}  // anch::rest::oauth2

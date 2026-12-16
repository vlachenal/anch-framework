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

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mapping.hpp"
#include "rest/client.hpp"
#include "rest/form.hpp"
#include "rest/oauth2/metadata.hpp"

namespace anch::rest::oauth2 {

  /*!
   * \brief Authentication of a client on the token endpoint (RFC 6749 section 2.3.1)
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  enum class ClientAuthentication {
    /*! \c client_secret_basic : HTTP Basic authentication (identifier and secret are form encoded first) */
    BASIC,
    /*! \c client_secret_post : identifier and secret in the request body */
    POST
  };

  /*!
   * \brief Credentials of a client
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct ClientCredentials {
    /*! Client identifier */
    std::string id;

    /*! Client secret, empty for a public client (its identifier is sent in the request body) */
    std::string secret = {};

    /*! Authentication method of the secret */
    anch::rest::oauth2::ClientAuthentication authentication = anch::rest::oauth2::ClientAuthentication::BASIC;
  };

  /*!
   * \brief Answer of the token endpoint (RFC 6749 section 5.1)
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct TokenResponse {
    /*! Access token */
    std::string accessToken = {};

    /*! Token type: always \c Bearer (case insensitive), other types are refused */
    std::string tokenType = {};

    /*! Lifetime in seconds */
    std::optional<std::int64_t> expiresIn = std::nullopt;

    /*! Refresh token */
    std::optional<std::string> refreshToken = std::nullopt;

    /*! Granted scopes, separated by spaces: empty when they are the requested ones */
    std::optional<std::string> scope = std::nullopt;

    /*! OpenID Connect ID token: it is not verified */
    std::optional<std::string> idToken = std::nullopt;
  };

}  // anch::rest::oauth2

/*!
 * \brief \ref anch::rest::oauth2::TokenResponse mapping
 *
 * \since 0.5
 */
template<>
struct anch::Mapping<anch::rest::oauth2::TokenResponse> {
  /*!
   * Register fields
   *
   * \param mapper the mapper
   */
  static void
  registerObject(anch::ObjectMapper<anch::rest::oauth2::TokenResponse> auto& mapper) {
    mapper
      .registerField("access_token", &anch::rest::oauth2::TokenResponse::accessToken)
      .registerField("token_type", &anch::rest::oauth2::TokenResponse::tokenType)
      .registerField("expires_in", &anch::rest::oauth2::TokenResponse::expiresIn)
      .registerField("refresh_token", &anch::rest::oauth2::TokenResponse::refreshToken)
      .registerField("scope", &anch::rest::oauth2::TokenResponse::scope)
      .registerField("id_token", &anch::rest::oauth2::TokenResponse::idToken);
  }
};

namespace anch::rest::oauth2 {

  /*! Additional parameters of a token request ( \c audience , \c resource , ...) */
  using Parameters = std::vector<std::pair<std::string, std::string>>;

  /*!
   * \brief Client of a token endpoint
   *
   * It is as thread safe as the client made by the factory.
   * \snippet{trimleft} anch-rest/examples/oidc/oidc.cpp token
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_REST_OAUTH2_EXPORT TokenClient {

    // Attributes +
  private:
    /*! HTTP client */
    std::shared_ptr<anch::rest::Client> _client;

    /*! Token endpoint path */
    std::string _path;

    /*! Client credentials */
    anch::rest::oauth2::ClientCredentials _credentials;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref TokenClient constructor
     *
     * \param factory the clients factory
     * \param tokenEndpoint the token endpoint URL ( \ref ProviderMetadata::tokenEndpoint )
     * \param credentials the client credentials
     * \param policy the rules on the URL
     *
     * \throw std::invalid_argument no factory, no client identifier, or URL refused by the rules
     */
    TokenClient(const anch::rest::oauth2::ClientFactory& factory, const std::string& tokenEndpoint,
		anch::rest::oauth2::ClientCredentials credentials,
		const anch::rest::oauth2::UrlPolicy& policy = anch::rest::oauth2::UrlPolicy());
    // Constructors -

    // Methods +
  public:
    /*!
     * Get a token for the client itself (grant \c client_credentials , RFC 6749 section 4.4)
     *
     * \param scopes the requested scopes, separated by spaces (empty: default scopes of the server)
     * \param parameters the additional parameters
     *
     * \return the tokens
     *
     * \throw OAuth2Error request refused or invalid answer
     * \throw anch::rest::TransportError the server can not be reached
     */
    anch::rest::oauth2::TokenResponse clientCredentials(std::string_view scopes = {},
							const anch::rest::oauth2::Parameters& parameters = {}) const;

    /*!
     * Renew a token (grant \c refresh_token , RFC 6749 section 6)
     *
     * \param refreshToken the refresh token ; when the answer has another one, it replaces it
     * \param parameters the additional parameters
     *
     * \return the tokens
     *
     * \throw OAuth2Error request refused ( \c invalid_grant : the user has to log in again) or invalid answer
     * \throw anch::rest::TransportError the server can not be reached
     */
    anch::rest::oauth2::TokenResponse refresh(std::string_view refreshToken,
					      const anch::rest::oauth2::Parameters& parameters = {}) const;

    /*!
     * Exchange an authorization code (grant \c authorization_code with PKCE, RFC 6749 section 4.1.3 and RFC 7636)
     *
     * \param code the code
     * \param redirectUri the redirection URI of the authorization request
     * \param codeVerifier the code verifier (see \ref codeChallenge )
     * \param parameters the additional parameters
     *
     * \return the tokens
     *
     * \throw OAuth2Error request refused or invalid answer
     * \throw anch::rest::TransportError the server can not be reached
     */
    anch::rest::oauth2::TokenResponse exchange(std::string_view code, std::string_view redirectUri,
					       std::string_view codeVerifier,
					       const anch::rest::oauth2::Parameters& parameters = {}) const;

  private:
    /*!
     * Send a token request
     *
     * \param form the grant parameters
     * \param parameters the additional parameters
     *
     * \return the tokens
     */
    anch::rest::oauth2::TokenResponse send(anch::rest::Form form, const anch::rest::oauth2::Parameters& parameters) const;
    // Methods -

  };

}  // anch::rest::oauth2

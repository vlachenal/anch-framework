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

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "mapping.hpp"
#include "rest/client.hpp"

namespace anch::rest::oauth2 {

  /*!
   * Clients factory: makes the anch-rest client of a base URL ( \c https://idp.example.com ). The endpoints of a
   * provider can be on several hosts ; the application chooses the transport, its timeouts and its certificates.
   * Transports must not follow redirections.
   *
   * \since 0.5
   */
  using ClientFactory = std::function<std::shared_ptr<anch::rest::Client>(const std::string& baseUrl)>;

  /*!
   * \brief Rules on the URLs of a provider
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct UrlPolicy {
    /*! Accept \c http URLs on every host: secrets and tokens are sent in clear text (test networks only). They are
     *  always accepted on the loopback interface ( \c localhost , \c 127.0.0.0/8 , \c [::1] ). */
    bool allowHttp = false;
  };

  /*!
   * \brief Metadata of an OpenID Connect provider or OAuth 2.0 authorization server
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct ProviderMetadata {
    /*! Issuer identifier ( \c iss claim of its tokens) */
    std::string issuer = {};

    /*! Token endpoint */
    std::string tokenEndpoint = {};

    /*! Authorization endpoint (login page) */
    std::optional<std::string> authorizationEndpoint = std::nullopt;

    /*! Keys of the issuer (JWK set) */
    std::optional<std::string> jwksUri = std::nullopt;

    /*! User information endpoint */
    std::optional<std::string> userinfoEndpoint = std::nullopt;

    /*! Logout endpoint */
    std::optional<std::string> endSessionEndpoint = std::nullopt;

    /*! The authorization answers always have the issuer ( \c iss parameter, RFC 9207) */
    std::optional<bool> issuerParameter = std::nullopt;
  };

}  // anch::rest::oauth2

/*!
 * \brief \ref anch::rest::oauth2::ProviderMetadata mapping
 *
 * \since 0.5
 */
template<>
struct anch::Mapping<anch::rest::oauth2::ProviderMetadata> {
  /*!
   * Register fields
   *
   * \param mapper the mapper
   */
  static void
  registerObject(anch::ObjectMapper<anch::rest::oauth2::ProviderMetadata> auto& mapper) {
    mapper
      .registerField("issuer", &anch::rest::oauth2::ProviderMetadata::issuer)
      .registerField("token_endpoint", &anch::rest::oauth2::ProviderMetadata::tokenEndpoint)
      .registerField("authorization_endpoint", &anch::rest::oauth2::ProviderMetadata::authorizationEndpoint)
      .registerField("jwks_uri", &anch::rest::oauth2::ProviderMetadata::jwksUri)
      .registerField("userinfo_endpoint", &anch::rest::oauth2::ProviderMetadata::userinfoEndpoint)
      .registerField("end_session_endpoint", &anch::rest::oauth2::ProviderMetadata::endSessionEndpoint)
      .registerField("authorization_response_iss_parameter_supported", &anch::rest::oauth2::ProviderMetadata::issuerParameter);
  }
};

namespace anch::rest::oauth2 {

  /*!
   * Read the metadata of a provider: \c GET of \c {issuer}/.well-known/openid-configuration (OpenID Connect Discovery)
   * \snippet{trimleft} anch-rest/examples/oidc/oidc.cpp discover
   *
   * \param factory the clients factory
   * \param issuer the issuer identifier
   * \param policy the rules on the URLs (issuer and endpoints)
   *
   * \return the metadata: its issuer is exactly the requested one
   *
   * \throw std::invalid_argument no factory, or issuer refused by the rules
   * \throw OAuth2Error invalid answer: status, document, other issuer, endpoint refused by the rules
   * \throw anch::rest::TransportError the provider can not be reached
   *
   * \since 0.5
   */
  ANCH_REST_OAUTH2_EXPORT ProviderMetadata discover(const ClientFactory& factory, const std::string& issuer,
						    const UrlPolicy& policy = UrlPolicy());

  /*!
   * Check an URL of a provider, and split it
   *
   * \param url the absolute URL: \c https , or \c http when the rules accept it, without user nor fragment
   * \param policy the rules
   *
   * \return the base URL ( \c https://host:port ) and the path with its query ( \c / when it is empty)
   *
   * \throw std::invalid_argument URL refused
   *
   * \since 0.5
   */
  ANCH_REST_OAUTH2_EXPORT std::pair<std::string, std::string> splitUrl(const std::string& url,
								       const UrlPolicy& policy = UrlPolicy());

}  // anch::rest::oauth2

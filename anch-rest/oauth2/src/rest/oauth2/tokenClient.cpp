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
#include "rest/oauth2/tokenClient.hpp"

#include <algorithm>
#include <stdexcept>

#include "crypto/b2t/base64.hpp"
#include "rest/formCodec.hpp"
#include "rest/headers.hpp"
#include "rest/oauth2/error.hpp"
#include "rest/response.hpp"
#include "rest/status.hpp"

#include "rest/oauth2/detail.hpp"

using anch::rest::Form;
using anch::rest::FormUrlEncoded;
using anch::rest::Response;
using anch::rest::oauth2::ClientAuthentication;
using anch::rest::oauth2::ClientCredentials;
using anch::rest::oauth2::ClientFactory;
using anch::rest::oauth2::OAuth2Error;
using anch::rest::oauth2::Parameters;
using anch::rest::oauth2::TokenClient;
using anch::rest::oauth2::TokenResponse;
using anch::rest::oauth2::UrlPolicy;

namespace {

  /*!
   * \brief Error answer of the token endpoint
   */
  struct ErrorResponse {
    /*! Code */
    std::string error = {};
    /*! Description */
    std::optional<std::string> description = std::nullopt;
  };

}

template<>
struct anch::Mapping<ErrorResponse> {
  static void
  registerObject(anch::ObjectMapper<ErrorResponse> auto& mapper) {
    mapper
      .registerField("error", &ErrorResponse::error)
      .registerField("error_description", &ErrorResponse::description);
  }
};

namespace {

  bool
  isBearer(std::string_view type) noexcept {
    constexpr std::string_view bearer = "bearer";
    return std::equal(type.begin(), type.end(), bearer.begin(), bearer.end(), [](char left, char right) {
      return (left >= 'A' && left <= 'Z' ? static_cast<char>(left - 'A' + 'a') : left) == right;
    });
  }

}

TokenClient::TokenClient(const ClientFactory& factory, const std::string& tokenEndpoint, ClientCredentials credentials,
			 const UrlPolicy& policy):
  _client(),
  _path(),
  _credentials(std::move(credentials)) {
  if(!factory) {
    throw std::invalid_argument("OAuth 2.0 token client without clients factory");
  }
  if(_credentials.id.empty()) {
    throw std::invalid_argument("OAuth 2.0 token client without client identifier");
  }
  auto [base, path] = splitUrl(tokenEndpoint, policy);
  _path = std::move(path);
  _client = factory(base);
  if(!_client) {
    throw std::invalid_argument("OAuth 2.0 token client without client");
  }
}

TokenResponse
TokenClient::clientCredentials(std::string_view scopes, const Parameters& parameters) const {
  Form form;
  form.add("grant_type", std::string("client_credentials"));
  if(!scopes.empty()) {
    form.add("scope", std::string(scopes));
  }
  return send(std::move(form), parameters);
}

TokenResponse
TokenClient::refresh(std::string_view refreshToken, const Parameters& parameters) const {
  Form form;
  form.add("grant_type", std::string("refresh_token")).add("refresh_token", std::string(refreshToken));
  return send(std::move(form), parameters);
}

TokenResponse
TokenClient::exchange(std::string_view code, std::string_view redirectUri, std::string_view codeVerifier,
		      const Parameters& parameters) const {
  Form form;
  form.add("grant_type", std::string("authorization_code"))
    .add("code", std::string(code))
    .add("redirect_uri", std::string(redirectUri))
    .add("code_verifier", std::string(codeVerifier));
  return send(std::move(form), parameters);
}

TokenResponse
TokenClient::send(Form form, const Parameters& parameters) const {
  for(const auto& [name, value] : parameters) {
    form.add(name, value);
  }
  const bool basic = !_credentials.secret.empty() && _credentials.authentication == ClientAuthentication::BASIC;
  if(!basic) {
    form.add("client_id", _credentials.id);
    if(!_credentials.secret.empty()) {
      form.add("client_secret", _credentials.secret);
    }
  }
  auto call = _client->post(_path).header(anch::rest::header::ACCEPT, "application/json").body<FormUrlEncoded>(form);
  if(basic) {
    // Identifier and secret are form encoded (RFC 6749 section 2.3.1): not the basicAuth filter
    call.header(anch::rest::header::AUTHORIZATION, "Basic "
		+ anch::crypto::Base64::encode(FormUrlEncoded::encode(_credentials.id) + ':'
					       + FormUrlEncoded::encode(_credentials.secret)));
  }
  const Response response = std::move(call).send();
  if(response.getStatus() != anch::rest::Status::OK) {
    const std::optional<ErrorResponse> error = detail::readJson<ErrorResponse>(response);
    if(error && !error->error.empty()) {
      throw OAuth2Error(error->error, error->description.value_or(""));
    }
    throw OAuth2Error("", "token endpoint: HTTP status " + std::to_string(anch::rest::code(response.getStatus())));
  }
  std::optional<TokenResponse> tokens = detail::readJson<TokenResponse>(response);
  if(!tokens || tokens->accessToken.empty()) {
    throw OAuth2Error("", "invalid answer of the token endpoint");
  }
  if(!isBearer(tokens->tokenType)) {
    throw OAuth2Error("", "token type '" + tokens->tokenType + "' is not supported");
  }
  return *std::move(tokens);
}

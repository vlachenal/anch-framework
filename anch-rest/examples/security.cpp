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
#include "rest/api.hpp"
#include "rest/client.hpp"
#include "rest/jwks.hpp"
#include "rest/jwtAuthenticator.hpp"
#include "rest/transport.hpp"
#include "rest/security.hpp"

#include <chrono>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "crypto/b2t/base64.hpp"
#include "crypto/secretKey.hpp"
#include "jwt/keySet.hpp"
#include "jwt/signer.hpp"
#include "jwt/verifier.hpp"

namespace {

  /*! User of the application, kept as principal details */
  struct User {
    int id;
  };

  /*! Identity provider of the example (no network): empty JWK set */
  class IssuerTransport: public anch::rest::Transport {
  public:
    anch::rest::Response
    send(const std::string&, const anch::rest::Request&) override {
      return anch::rest::Response().contentType("application/json").body(R"({"keys":[]})");
    }
  };

  std::optional<User>
  findUser(std::string_view name, std::string_view password) {
    // Example only: store salted and slow password hashes, compare them in constant time
    if(name == "alice" && password == "wonderland") {
      return User{42};
    }
    return std::nullopt;
  }

  void
  call(anch::rest::Api& api, anch::rest::Method method, std::string_view target, const std::string& authorization) {
    anch::rest::Request request(method, target);
    if(!authorization.empty()) {
      request.getHeaders().set(anch::rest::header::AUTHORIZATION, authorization);
    }
    anch::rest::Response response = api.handle(request);
    std::cout << anch::rest::toString(method) << ' ' << target << ": " << anch::rest::code(response.getStatus());
    if(response.hasBody()) {
      std::cout << ' ';
      response.writeBody(std::cout);
    }
    std::cout << std::endl;
  }

}

int
main() {
  //! [basic]
  auto basic = std::make_shared<const anch::rest::BasicAuthenticator>("pets",
    [](std::string_view name, std::string_view password) -> std::optional<anch::rest::Principal> {
      std::optional<User> user = findUser(name, password);
      if(!user) {
	return std::nullopt; // 401
      }
      return anch::rest::Principal{.name = std::string(name), .roles = {"admin"}, .details = *user};
    });
  //! [basic]

  //! [bearer]
  auto apiKeys = std::make_shared<const anch::rest::BearerAuthenticator>("pets",
    [](std::string_view token) -> std::optional<anch::rest::Principal> {
      if(token == "service-api-key") { // Example only: opaque tokens are looked up in a store
	return anch::rest::Principal{.name = "service", .roles = {"reader"}};
      }
      return std::nullopt;
    });
  //! [bearer]
  static_cast<void>(apiKeys);

  //! [apikey]
  auto partners = std::make_shared<const anch::rest::ApiKeyAuthenticator>("partner_key", "X-API-Key",
    anch::rest::ApiKeyLocation::HEADER, [](std::string_view key) -> std::optional<anch::rest::Principal> {
      if(key == "partner-1-key") { // Example only: compare key hashes in constant time
	return anch::rest::Principal{.name = "partner-1", .roles = {"read:pets"}};
      }
      return std::nullopt;
    });
  //! [apikey]

  //! [jwt]
  auto secret = std::make_shared<const anch::crypto::SecretKey>(std::size_t{32});
  anch::jwt::Verifier verifier({anch::jwt::VerificationKey::hmac(anch::jwt::Algorithm::HS256, secret)},
			       {.issuer = "https://auth.example.com"});
  auto jwt = std::make_shared<const anch::rest::JwtAuthenticator>(std::move(verifier),
    anch::rest::JwtAuthenticatorOptions{.realm = "pets", .rolesClaim = "scope"}); // "scope": "read:pets write:pets"
  //! [jwt]

  //! [jwks]
  // Keys of the identity provider (jwks_uri), cached and rotated: anch::rest::CurlTransport in a real application
  auto idp = std::make_shared<anch::rest::Client>(std::make_unique<IssuerTransport>(), "https://idp.example.com");
  anch::jwt::Verifier idpVerifier(std::make_shared<const anch::jwt::RemoteKeySet>(
    anch::rest::jwksFetcher(idp, "/.well-known/jwks.json")), {.issuer = "https://idp.example.com"});
  auto oidc = std::make_shared<const anch::rest::JwtAuthenticator>(std::move(idpVerifier));
  //! [jwks]
  static_cast<void>(oidc);

  //! [api]
  anch::rest::Api api;
  api.security({.authenticators = {basic, jwt, partners}}); // routes are authenticated by default
  api.get("/health", []() { return anch::rest::Response().body("UP"); }).anonymous();
  api.get("/me", []() {
    return anch::rest::Response().body(anch::rest::SecurityContext::principal().name);
  });
  api.get("/pets", []() { return anch::rest::Response().body("[]"); }).roles({"admin", "read:pets"});
  api.put("/pets/{id}", [](const std::string&) {}).requirements({{"read:pets", "write:pets"}, {"admin"}}); // OpenAPI scopes
  api.get("/partners/pets", []() { return anch::rest::Response().body("[]"); }).schemes({"partner_key"});
  api.del("/pets/{id}", [](const std::string& id) {
    //! [context]
    const User* user = anch::rest::SecurityContext::details<User>(); // nullptr: not authenticated by Basic
    //! [context]
    return anch::rest::Response().body(id + " deleted by " + (user == nullptr ? std::string("?") : std::to_string(user->id)));
  }).roles({"admin"});
  //! [api]
  api.validate();

  anch::jwt::Claims claims;
  claims.issuer = "https://auth.example.com";
  claims.subject = "client-1";
  claims.expiration = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count() + 300;
  const std::string token = anch::jwt::Signer(anch::jwt::SigningKey::hmac(anch::jwt::Algorithm::HS256, secret))
    .signJson(claims, R"({"scope":"read:pets"})");
  const std::string alice = "Basic " + anch::crypto::Base64::encode(std::string("alice:wonderland"));

  call(api, anch::rest::Method::GET, "/health", "");                    // 200 UP
  call(api, anch::rest::Method::GET, "/me", "");                        // 401
  call(api, anch::rest::Method::GET, "/me", alice);                     // 200 alice
  call(api, anch::rest::Method::GET, "/pets", "Bearer " + token);       // 200 []
  call(api, anch::rest::Method::DELETE, "/pets/12", "Bearer " + token); // 403
  call(api, anch::rest::Method::DELETE, "/pets/12", alice);             // 200 12 deleted by 42
  return 0;
}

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
// Login delegated to an OpenID Connect provider: the example provider, in the same process (no network)
#include "apiTransport.hpp"
#include "oidcProvider.hpp"

#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "crypto/secretKey.hpp"
#include "rest/client.hpp"
#include "rest/oidc/login.hpp"

//! [claims]
// Claims of the application, nested ones included ("realm_access": {"roles": [...]} of Keycloak)
struct RealmAccess {
  std::vector<std::string> roles;
};

template<>
struct anch::Mapping<RealmAccess> {
  static void
  registerObject(anch::ObjectMapper<RealmAccess> auto& mapper) {
    mapper.registerField("roles", &RealmAccess::roles);
  }
};

struct UserClaims {
  std::optional<std::string> name;
  RealmAccess access;
};

template<>
struct anch::Mapping<UserClaims> {
  static void
  registerObject(anch::ObjectMapper<UserClaims> auto& mapper) {
    mapper
      .registerField("name", &UserClaims::name)
      .registerField("realm_access", &UserClaims::access);
  }
};

std::string
displayName(const anch::rest::oidc::Identity& user) {
  return user.claims<UserClaims>().name.value_or(user.subject);
}
//! [claims]

/*! Local session of the application, made from the identity (token, database, ...) */
anch::rest::SetCookie
session(const anch::rest::oidc::Identity& user) {
  return {.name = "__Host-session", .value = "session-of-" + std::to_string(displayName(user).size())};
}

int
main() {
  // Provider of the example +
  auto clients = std::make_shared<oidc::MemoryClients>(std::vector<oidc::Client>{
      {.id = "pets", .secret = "s3cr3t", .redirectUris = {"https://pets.example.com/auth/callback"},
       .scopes = {"openid", "profile"}}});
  std::unique_ptr<anch::rest::Api> provider = oidc::makeApi({.issuer = "https://idp.example.com/oidc"},
							    std::make_shared<oidc::MemoryUsers>(), clients);
  // Provider of the example -

  //! [login]
  // One client by host: anch::rest::CurlTransport in a real application
  const anch::rest::oauth2::ClientFactory factory = [&provider](const std::string& baseUrl) {
    return std::make_shared<anch::rest::Client>(std::make_unique<ApiTransport>(*provider), baseUrl);
  };
  // The key is in the configuration of the application: the same one for all its processes
  auto store = std::make_shared<const anch::rest::oidc::SealedStateStore>(anch::crypto::SecretKey::generate(32));
  const anch::rest::oidc::OidcLogin login(factory, {.issuer = "https://idp.example.com/oidc",
						    .client = {.id = "pets", .secret = "s3cr3t"},
						    .redirectUri = "https://pets.example.com/auth/callback",
						    .store = store,
						    .scopes = "openid profile"});
  //! [login]

  anch::rest::Api api;
  //! [routes]
  // GET /auth/login?returnTo=/pets/1
  api.get("/auth/login", [&login](const anch::rest::Request& request) { return login.start(request); });
  api.get("/auth/callback", [&login](const anch::rest::Request& request) {
    const anch::rest::oidc::Identity user = login.finish(request); // OidcError: 400, 403 or 503
    anch::rest::Response response(anch::rest::Status::SEE_OTHER);
    response.header(anch::rest::header::LOCATION, user.returnTo).cookie(session(user));
    login.clear(request, response);
    return response;
  });
  //! [routes]
  api.validate();

  anch::rest::Request begin(anch::rest::Method::GET, "/auth/login?returnTo=/pets/1");
  const anch::rest::Response started = api.handle(begin);
  anch::rest::Request forged(anch::rest::Method::GET, "/auth/callback?code=forged");
  const anch::rest::Response refused = api.handle(forged);
  std::cout << anch::rest::code(started.getStatus()) << ' ' << anch::rest::code(refused.getStatus()) << std::endl;
  return started.getStatus() == anch::rest::Status::FOUND && refused.getStatus() == anch::rest::Status::BAD_REQUEST ? 0 : 1;
}

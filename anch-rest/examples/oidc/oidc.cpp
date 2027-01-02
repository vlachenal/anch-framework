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
// OAuth 2.0 client with the example OpenID Connect provider, in the same process (no network)
#include "apiTransport.hpp"
#include "oidcProvider.hpp"

#include <iostream>
#include <memory>
#include <string>

#include "rest/auth.hpp"
#include "rest/client.hpp"
#include "rest/oauth2/metadata.hpp"
#include "rest/oauth2/tokenClient.hpp"
#include "rest/oauth2/tokenProvider.hpp"

int
main() {
  // Provider of the example +
  const std::string issuer = "https://idp.example.com/oidc";
  auto users = std::make_shared<oidc::MemoryUsers>();
  users->add("alice", "wonderland", {.subject = "u-1", .name = "Alice Liddell", .email = "alice@example.com"});
  auto clients = std::make_shared<oidc::MemoryClients>(std::vector<oidc::Client>{
      {.id = "stock-service", .secret = "s3cr3t", .scopes = {"read:pets"}, .service = true}});
  std::unique_ptr<anch::rest::Api> provider = oidc::makeApi({.issuer = issuer}, users, clients);
  // Provider of the example -

  //! [discover]
  // One client by host: anch::rest::CurlTransport in a real application
  const anch::rest::oauth2::ClientFactory factory = [&provider](const std::string& baseUrl) {
    return std::make_shared<anch::rest::Client>(std::make_unique<ApiTransport>(*provider), baseUrl);
  };
  const anch::rest::oauth2::ProviderMetadata metadata = anch::rest::oauth2::discover(factory, issuer);
  //! [discover]

  //! [token]
  anch::rest::oauth2::TokenClient tokens(factory, metadata.tokenEndpoint, {.id = "stock-service", .secret = "s3cr3t"});
  const anch::rest::oauth2::TokenResponse token = tokens.clientCredentials("read:pets");
  //! [token]
  std::cout << token.tokenType << " token, " << token.expiresIn.value_or(0) << " s" << std::endl;

  anch::rest::Client petsClient(std::make_unique<ApiTransport>(*provider), "https://pets.example.com/oidc");
  //! [provider]
  // Every request has a valid token: it is requested once, then renewed before its expiration or after a 401
  petsClient.filter(anch::rest::bearerAuth(anch::rest::oauth2::clientCredentialsProvider(tokens, {.scopes = "read:pets"})));
  //! [provider]
  // 403: this token is valid, but /userinfo needs the token of a user
  std::cout << anch::rest::code(petsClient.get("/userinfo").send().getStatus()) << std::endl;
  return 0;
}

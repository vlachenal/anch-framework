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
// nginx application of the example provider, to log in with a browser (single worker process: grants are in memory):
//   worker_processes 1;
//   location /oidc/ { anch_rest_app libanch-example-oidc-nginx-app.so "http://localhost:8090/oidc http://localhost:8080/callback"; }
// Configuration: issuer, then redirection URIs of the client "demo" (secret "demo-secret"). User: alice / wonderland.
#include "oidcProvider.hpp"

#include <sstream>
#include <string>
#include <string_view>

#include "rest/nginxApplication.hpp"

namespace {

  std::unique_ptr<anch::rest::Api>
  createProvider(std::string_view config) {
    std::istringstream input{std::string(config)};
    oidc::Options options;
    input >> options.issuer;
    oidc::Client client{.id = "demo", .secret = "demo-secret", .scopes = {"openid", "profile", "email", "offline_access", "api"},
			.service = true};
    for(std::string uri; input >> uri;) {
      client.redirectUris.push_back(uri);
    }
    auto users = std::make_shared<oidc::MemoryUsers>();
    users->add("alice", "wonderland", {.subject = "u-1", .name = "Alice Liddell", .email = "alice@example.com", .roles = {"admin"}});
    users->add("bob", "builder", {.subject = "u-2", .name = "Bob", .email = "bob@example.com"});
    return oidc::makeApi(std::move(options), std::move(users), std::make_shared<oidc::MemoryClients>(std::vector{client}));
  }

}

ANCH_REST_APPLICATION(createProvider)

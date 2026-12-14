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
#include "secured-client.hpp"
#include "secured-server.hpp"

#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "crypto/b2t/base64.hpp"
#include "rest/api.hpp"
#include "rest/auth.hpp"
#include "rest/client.hpp"
#include "rest/httpError.hpp"
#include "rest/security.hpp"

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::rest::Method;
using anch::rest::Principal;
using anch::rest::Request;
using anch::rest::Response;
using anch::rest::SecurityContext;
using anch::rest::Status;

// Service +
namespace {

  std::string
  caller() {
    const Principal* principal = SecurityContext::current();
    return principal == nullptr ? std::string("anonymous") : principal->scheme + ':' + principal->name;
  }

  class Service: public secured::model::SecuredPetsService {
  public:
    std::string health() override {
      return "UP";
    }

    std::string listPets() override {
      return caller();
    }

    void updatePet(int64_t) override {
      // Nothing to do
    }

    std::string partners() override {
      return caller();
    }

    std::string optional() override {
      return caller();
    }
  };

  /*! Transport which calls the API directly (no network) */
  class ApiTransport: public anch::rest::Transport {
  private:
    anch::rest::Api& _api;
    std::string _base;

  public:
    ApiTransport(anch::rest::Api& api, std::string base): _api(api), _base(std::move(base)) {
    }

    virtual Response send(const std::string& url, const Request& request) override {
      Request copy(request.getMethod(), std::string_view(url).substr(_base.size()));
      copy.getHeaders() = request.getHeaders();
      return _api.handle(copy);
    }
  };

  std::optional<Principal>
  user(std::string name, std::set<std::string, std::less<>> roles) {
    return Principal{.name = std::move(name), .roles = std::move(roles)};
  }

  std::shared_ptr<const anch::rest::ApiKeyAuthenticator>
  apiKey(std::string_view scheme, std::string_view name, anch::rest::ApiKeyLocation location) {
    return std::make_shared<const anch::rest::ApiKeyAuthenticator>(scheme, name, location, [](std::string_view key) {
      return key == "partner" ? user("partner", {}) : std::nullopt;
    });
  }

  /*!
   * API of the generated endpoints with Basic, Bearer (tokens are role lists) and API keys authenticators
   */
  struct Fixture {
    Service service;
    anch::rest::Api api;

    Fixture() {
      api.security({.authenticators = {
	    std::make_shared<const anch::rest::BasicAuthenticator>("pets", [](std::string_view name, std::string_view password) {
	      return password == "pwd" ? user(std::string(name), {}) : std::nullopt;
	    }),
	    std::make_shared<const anch::rest::BearerAuthenticator>("pets", [](std::string_view token) -> std::optional<Principal> {
	      // Example only: tokens with their scopes
	      if(token == "writer") {
		return user("client", {"read:pets", "write:pets"});
	      }
	      if(token == "reader") {
		return user("client", {"read:pets"});
	      }
	      return user("client", {std::string(token)});
	    }),
	    apiKey("partnerKey", "X-API-Key", anch::rest::ApiKeyLocation::HEADER),
	    apiKey("queryKey", "api_key", anch::rest::ApiKeyLocation::QUERY),
	    apiKey("cookieKey", "session", anch::rest::ApiKeyLocation::COOKIE)}});
      secured::model::registerEndpoints(api, service);
      api.validate();
    }
  };

  Response
  call(anch::rest::Api& api, Method method, std::string_view target, std::string_view header = "", std::string_view value = "") {
    Request request(method, target);
    request.getHeaders().set("Accept", "text/plain");
    if(!header.empty()) {
      request.getHeaders().set(header, value);
    }
    return api.handle(request);
  }

  void
  expect(const Response& response, Status status, std::string_view what) {
    anch::ut::assertThat(response.getStatus() == status, "{}: expected {}, found {}", what, anch::rest::code(status),
			 anch::rest::code(response.getStatus()));
  }

}
// Service -

void
testSecurityServer() {
  Fixture fixture;
  anch::rest::Api& api = fixture.api;
  const std::string basic = "Basic " + anch::crypto::Base64::encode(std::string("alice:pwd"));
  // security: [] and [{}, ...]
  expect(call(api, Method::GET, "/health"), Status::OK, "anonymous route");
  anch::ut::assertThat(call(api, Method::GET, "/optional").content() == "anonymous", "Optional authentication");
  anch::ut::assertThat(call(api, Method::GET, "/optional", "Authorization", "Bearer x").content() == "Bearer:client",
		       "Optional authentication with credentials");
  // Document security: Bearer or Basic
  expect(call(api, Method::GET, "/pets"), Status::UNAUTHORIZED, "anonymous on document security");
  anch::ut::assertThat(call(api, Method::GET, "/pets", "Authorization", basic).content() == "Basic:alice", "Basic expected");
  expect(call(api, Method::GET, "/pets", "X-API-Key", "partner"), Status::UNAUTHORIZED, "API key on Bearer or Basic route");
  // Scopes: read:pets and write:pets, or admin
  expect(call(api, Method::PUT, "/pets/1", "Authorization", "Bearer writer"), Status::NO_CONTENT, "read and write");
  expect(call(api, Method::PUT, "/pets/1", "Authorization", "Bearer admin"), Status::NO_CONTENT, "admin");
  expect(call(api, Method::PUT, "/pets/1", "Authorization", "Bearer reader"), Status::FORBIDDEN, "read only");
  expect(call(api, Method::PUT, "/pets/1", "Authorization", basic), Status::UNAUTHORIZED, "Basic on OAuth route");
  // API keys
  anch::ut::assertThat(call(api, Method::GET, "/partners", "X-API-Key", "partner").content() == "partnerKey:partner", "Header key");
  anch::ut::assertThat(call(api, Method::GET, "/partners?api_key=partner").content() == "queryKey:partner", "Query key");
  anch::ut::assertThat(call(api, Method::GET, "/partners", "Cookie", "session=partner").content() == "cookieKey:partner", "Cookie key");
  expect(call(api, Method::GET, "/partners", "Authorization", basic), Status::UNAUTHORIZED, "Basic on API key route");
  // mutualTLS operation is not generated
  expect(call(api, Method::GET, "/certificates"), Status::NOT_FOUND, "mutualTLS operation");
}

void
testSecurityClient() {
  Fixture fixture;
  auto client = [&fixture](anch::rest::Filter filter) {
    auto rest = std::make_unique<anch::rest::Client>(std::make_unique<ApiTransport>(fixture.api, "http://localhost"), "http://localhost");
    rest->header("Cookie", "theme=dark");
    if(filter) {
      rest->filter(std::move(filter));
    }
    return rest;
  };
  auto partner = [&](anch::rest::Filter filter) {
    auto rest = client(std::move(filter));
    return secured::model::SecuredPetsClient(*rest).partners();
  };
  anch::ut::assertThat(partner(secured::model::SecuredPetsClient::partnerKeyAuth("partner")) == "partnerKey:partner", "Header key filter");
  anch::ut::assertThat(partner(secured::model::SecuredPetsClient::queryKeyAuth("partner")) == "queryKey:partner", "Query key filter");
  anch::ut::assertThat(partner(secured::model::SecuredPetsClient::cookieKeyAuth("partner")) == "cookieKey:partner", "Cookie key filter");
  auto bearer = client(anch::rest::bearerAuth("admin"));
  secured::model::SecuredPetsClient(*bearer).updatePet(1);
  auto anonymous = client(nullptr);
  try {
    secured::model::SecuredPetsClient(*anonymous).listPets();
    anch::ut::fail("HttpError expected");
  } catch(const anch::rest::HttpError& error) {
    anch::ut::assertThat(error.getStatus() == Status::UNAUTHORIZED, "401 expected");
  }
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH OpenAPI security unit tests")
    .description("Test security of the endpoints generated from secured.json")
    .add("security-server", testSecurityServer)
    .add("security-client", testSecurityClient)
    ;
}

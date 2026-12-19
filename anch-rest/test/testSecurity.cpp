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
#include "rest/httpException.hpp"
#include "rest/security.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "crypto/b2t/base64.hpp"

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::rest::Access;
using anch::rest::Api;
using anch::rest::BasicAuthenticator;
using anch::rest::BearerAuthenticator;
using anch::rest::HttpException;
using anch::rest::Method;
using anch::rest::Principal;
using anch::rest::Request;
using anch::rest::Response;
using anch::rest::SecurityContext;
using anch::rest::Status;

// Helpers +
namespace {

  /*! Application details of a principal */
  struct Account {
    int id;
  };

  std::string
  bodyOf(const Response& response) {
    std::ostringstream out;
    response.writeBody(out);
    return out.str();
  }

  std::string
  basic(std::string_view credentials) {
    return "Basic " + anch::crypto::Base64::encode(std::string(credentials));
  }

  Response
  call(Api& api, Method method, std::string_view target, std::vector<std::pair<std::string, std::string>> headers = {}) {
    Request request(method, target);
    for(const auto& [name, value] : headers) {
      request.getHeaders().add(name, value);
    }
    return api.handle(request);
  }

  void
  expectStatus(const Response& response, Status expected, std::string_view what) {
    anch::ut::assertThat(response.getStatus() == expected, "{}: expected status {}, found {}", what,
			 anch::rest::code(expected), anch::rest::code(response.getStatus()));
  }

  std::vector<std::string>
  challenges(const Response& response) {
    const std::vector<std::string_view> values = response.getHeaders().getAll(anch::rest::header::WWW_AUTHENTICATE);
    return std::vector<std::string>(values.begin(), values.end());
  }

  std::shared_ptr<const BasicAuthenticator>
  basicAuthenticator() {
    return std::make_shared<const BasicAuthenticator>("pets", [](std::string_view user, std::string_view password)
      -> std::optional<Principal> {
      // Example only: compare password hashes in constant time
      if(user == "alice" && password == "secret:with:colons") {
	return Principal{.name = "alice", .roles = {"admin", "user"}, .details = Account{42}};
      }
      if(user == "bob" && password == "pwd") {
	return Principal{.name = "bob", .roles = {"user"}};
      }
      return std::nullopt;
    });
  }

  std::shared_ptr<const BearerAuthenticator>
  bearerAuthenticator() {
    return std::make_shared<const BearerAuthenticator>("pets", [](std::string_view token) -> std::optional<Principal> {
      if(token == "valid-token") {
	return Principal{.name = "service", .roles = {"reader"}};
      }
      if(token == "expired") {
	throw HttpException(Status::UNAUTHORIZED)
	  .header(anch::rest::header::WWW_AUTHENTICATE, "Bearer realm=\"pets\", error=\"invalid_token\", error_description=\"expired\"");
      }
      return std::nullopt;
    });
  }

  /*!
   * API: who, open, admin, reader routes
   */
  Api
  securedApi() {
    Api api;
    api.security({.authenticators = {basicAuthenticator(), bearerAuthenticator()}});
    api.get("/who", []() {
      const Principal& principal = SecurityContext::principal();
      return Response().body(principal.name + ' ' + principal.scheme);
    });
    api.get("/open", []() {
      const Principal* principal = SecurityContext::current();
      return Response().body(principal == nullptr ? std::string("anonymous") : principal->name);
    }).anonymous();
    api.del("/pets/{id}", [](const std::string& id) {
      const Account* account = SecurityContext::details<Account>();
      return Response().body(id + " deleted by " + (account == nullptr ? std::string("?") : std::to_string(account->id)));
    }).roles({"admin"});
    api.get("/pets", []() { return Response().body("pets"); }).roles({"admin", "reader"});
    api.get("/principal", []() {
      // Anonymous route which needs a principal
      return Response().body(SecurityContext::principal().name);
    }).anonymous();
    api.get("/limited", []() -> Response {
      throw HttpException(Status::TOO_MANY_REQUESTS, "slow down").header("Retry-After", "60");
    }).anonymous();
    api.validate();
    return api;
  }

}
// Helpers -

void
testBasic() {
  Api api = securedApi();
  Response ok = call(api, Method::GET, "/who", {{"Authorization", basic("alice:secret:with:colons")}});
  expectStatus(ok, Status::OK, "valid credentials");
  anch::ut::assertThat(bodyOf(ok) == "alice Basic", "Unexpected principal '{}'", bodyOf(ok));
  Response scheme = call(api, Method::GET, "/who", {{"Authorization", "bAsIc   " + basic("bob:pwd").substr(6)}});
  anch::ut::assertThat(bodyOf(scheme) == "bob Basic", "Scheme is case insensitive, spaces are skipped: '{}'", bodyOf(scheme));
  for(const std::string& invalid : {basic("alice:wrong"), basic("alice"), basic(":pwd"), std::string("Basic YWxpY2U6cHdk="),
				     std::string("Basic !!!!"), std::string("Basic"), std::string("Basic YWJj ZGVm")}) {
    Response refused = call(api, Method::GET, "/who", {{"Authorization", invalid}});
    expectStatus(refused, Status::UNAUTHORIZED, invalid);
    anch::ut::assertThat(challenges(refused) == std::vector<std::string>{"Basic realm=\"pets\", charset=\"UTF-8\""},
			 "{}: unexpected challenge", invalid);
    anch::ut::assertThat(!refused.hasBody(), "{}: 401 has no body", invalid);
  }
}

void
testBearer() {
  Api api = securedApi();
  Response ok = call(api, Method::GET, "/who", {{"Authorization", "Bearer valid-token"}});
  anch::ut::assertThat(bodyOf(ok) == "service Bearer", "Unexpected principal '{}'", bodyOf(ok));
  for(const char* invalid : {"Bearer unknown", "Bearer ", "Bearer a b", "Bearer =abc", "Bearer a\"b"}) {
    Response refused = call(api, Method::GET, "/who", {{"Authorization", invalid}});
    expectStatus(refused, Status::UNAUTHORIZED, invalid);
    anch::ut::assertThat(challenges(refused) == std::vector<std::string>{"Bearer realm=\"pets\", error=\"invalid_token\""},
			 "{}: unexpected challenge", invalid);
  }
  Response expired = call(api, Method::GET, "/who", {{"Authorization", "Bearer expired"}});
  expectStatus(expired, Status::UNAUTHORIZED, "expired");
  anch::ut::assertThat(challenges(expired).size() == 1 && challenges(expired)[0].ends_with("error_description=\"expired\""),
		       "Authenticator challenge has to be kept");
}

void
testAccessRules() {
  Api api = securedApi();
  // Default access: authenticated
  Response anonymous = call(api, Method::GET, "/who");
  expectStatus(anonymous, Status::UNAUTHORIZED, "anonymous");
  anch::ut::assertThat(challenges(anonymous) == std::vector<std::string>{"Basic realm=\"pets\", charset=\"UTF-8\"", "Bearer realm=\"pets\""},
		       "One challenge by authenticator expected");
  anch::ut::assertThat(!anonymous.hasBody(), "401 has no body");
  // Anonymous route
  anch::ut::assertThat(bodyOf(call(api, Method::GET, "/open")) == "anonymous", "Anonymous route has to be open");
  anch::ut::assertThat(bodyOf(call(api, Method::GET, "/open", {{"Authorization", "Bearer valid-token"}})) == "service",
		       "Anonymous route sees principal");
  expectStatus(call(api, Method::GET, "/open", {{"Authorization", basic("alice:wrong")}}), Status::UNAUTHORIZED,
	       "refused credentials on anonymous route");
  // Unknown scheme: anonymous
  expectStatus(call(api, Method::GET, "/open", {{"Authorization", "Digest username=\"alice\""}}), Status::OK, "unknown scheme");
  expectStatus(call(api, Method::GET, "/who", {{"Authorization", "Digest username=\"alice\""}}), Status::UNAUTHORIZED,
	       "unknown scheme on protected route");
  // Roles
  Response deleted = call(api, Method::DELETE, "/pets/12", {{"Authorization", basic("alice:secret:with:colons")}});
  anch::ut::assertThat(bodyOf(deleted) == "12 deleted by 42", "Unexpected body '{}'", bodyOf(deleted));
  Response forbidden = call(api, Method::DELETE, "/pets/12", {{"Authorization", basic("bob:pwd")}});
  expectStatus(forbidden, Status::FORBIDDEN, "missing role");
  anch::ut::assertThat(challenges(forbidden).empty() && !forbidden.hasBody(), "403 has no challenge and no body");
  expectStatus(call(api, Method::DELETE, "/pets/12"), Status::UNAUTHORIZED, "anonymous on role route");
  expectStatus(call(api, Method::GET, "/pets", {{"Authorization", "Bearer valid-token"}}), Status::OK, "one of the roles");
  expectStatus(call(api, Method::HEAD, "/pets", {{"Authorization", basic("bob:pwd")}}), Status::FORBIDDEN, "HEAD uses GET rule");
  // No authentication for unknown routes, methods and OPTIONS
  expectStatus(call(api, Method::GET, "/unknown"), Status::NOT_FOUND, "unknown route");
  expectStatus(call(api, Method::PUT, "/who"), Status::METHOD_NOT_ALLOWED, "unknown method");
  expectStatus(call(api, Method::OPTIONS, "/who"), Status::NO_CONTENT, "OPTIONS");
  // Several Authorization headers
  expectStatus(call(api, Method::GET, "/open", {{"Authorization", "Bearer valid-token"}, {"Authorization", "Bearer valid-token"}}),
	       Status::BAD_REQUEST, "several Authorization headers");
}

void
testContext() {
  Api api = securedApi();
  // Filters see principal
  std::string seen;
  api.filter([&seen](Request& request, const anch::rest::Next& next) {
    const Principal* principal = SecurityContext::current();
    seen = principal == nullptr ? "anonymous" : principal->name;
    return next(request);
  });
  call(api, Method::GET, "/who", {{"Authorization", basic("bob:pwd")}});
  anch::ut::assertThat(seen == "bob", "Filter has to see principal, found '{}'", seen);
  anch::ut::assertTrue(SecurityContext::current() == nullptr, "Principal has to be cleared after the call");
  call(api, Method::GET, "/who");
  anch::ut::assertThat(seen == "anonymous", "Principal of previous call must not be kept, found '{}'", seen);
  // Principal on anonymous route
  Response principal = call(api, Method::GET, "/principal");
  expectStatus(principal, Status::UNAUTHORIZED, "SecurityContext::principal without principal");
  anch::ut::assertThat(challenges(principal).size() == 2, "401 of an endpoint gets the challenges");
  // Exception headers
  Response limited = call(api, Method::GET, "/limited");
  expectStatus(limited, Status::TOO_MANY_REQUESTS, "exception headers");
  anch::ut::assertThat(limited.getHeaders().get("Retry-After") == "60" && bodyOf(limited) == "slow down",
		       "Exception headers and message expected");
  // Scopes
  Principal outer{.name = "outer"};
  Principal inner{.name = "inner"};
  {
    SecurityContext::Scope outerScope(&outer);
    {
      SecurityContext::Scope innerScope(&inner);
      anch::ut::assertTrue(SecurityContext::current() == &inner, "Inner scope principal expected");
      std::thread([]() {
	anch::ut::assertTrue(SecurityContext::current() == nullptr, "Other threads do not see principal");
      }).join();
    }
    anch::ut::assertTrue(SecurityContext::current() == &outer, "Outer scope principal has to be restored");
    anch::ut::assertTrue(SecurityContext::details<Account>() == nullptr, "No details expected");
  }
  anch::ut::assertTrue(SecurityContext::current() == nullptr, "No principal expected");
}

void
testConfiguration() {
  // Access rules without security
  Api unsecured;
  unsecured.get("/admin", []() { return Response(); }).roles({"admin"});
  unsecured.get("/open", []() { return Response(); });
  try {
    unsecured.validate();
    anch::ut::assertTrue(false, "Route with roles without security has to be refused");
  } catch(const std::logic_error& error) {
    anch::ut::assertThat(std::string_view(error.what()).find("GET /admin") != std::string_view::npos, "Unexpected error '{}'", error.what());
  }
  expectStatus(call(unsecured, Method::GET, "/open", {{"Authorization", "Bearer anything"}}), Status::OK, "no security");
  expectStatus(call(unsecured, Method::GET, "/admin"), Status::UNAUTHORIZED, "route with roles without security");
  // Default access
  Api open;
  open.security({.authenticators = {bearerAuthenticator()}, .defaultAccess = Access::ANONYMOUS});
  open.get("/open", []() { return Response(); });
  open.get("/private", []() { return Response(); }).authenticated();
  open.validate();
  expectStatus(call(open, Method::GET, "/open"), Status::OK, "anonymous default access");
  expectStatus(call(open, Method::GET, "/private"), Status::UNAUTHORIZED, "authenticated route");
  // Invalid options
  auto invalid = [](auto action, std::string_view what) {
    try {
      action();
      anch::ut::assertThat(false, "{} has to be refused", what);
    } catch(const std::invalid_argument&) {
      // Expected
    }
  };
  invalid([]() { Api api; api.security({}); }, "no authenticator");
  invalid([]() { Api api; api.security({.authenticators = {nullptr}}); }, "null authenticator");
  invalid([]() { Api api; api.security({.authenticators = {bearerAuthenticator(), bearerAuthenticator()}}); }, "two Bearer");
  invalid([]() { Api api; api.get("/", []() { return Response(); }).roles({}); }, "no role");
  invalid([]() { BasicAuthenticator("realm\n", [](std::string_view, std::string_view) { return std::optional<Principal>(); }); },
	  "control character in realm");
  invalid([]() { BearerAuthenticator("realm", nullptr); }, "no check");
  BearerAuthenticator quoted("my \"pets\" \\ api", [](std::string_view) { return std::optional<Principal>(); });
  anch::ut::assertThat(quoted.challenge() == "Bearer realm=\"my \\\"pets\\\" \\\\ api\"", "Unexpected quoting '{}'", quoted.challenge());
}

void
testRequirements() {
  Api api;
  auto key = std::make_shared<const anch::rest::ApiKeyAuthenticator>("api_key", "X-API-Key", anch::rest::ApiKeyLocation::HEADER,
    [](std::string_view value) -> std::optional<Principal> {
      if(value == "key-1") {
	return Principal{.name = "key-1", .roles = {"read"}};
      }
      return std::nullopt;
    });
  api.security({.authenticators = {basicAuthenticator(), bearerAuthenticator(), key}});
  api.get("/stock", []() { return Response().body(SecurityContext::principal().scheme); })
    .requirements({{"read", "write"}, {"admin"}});
  api.get("/bearer", []() { return Response(); }).schemes({"bearer"});
  api.get("/key", []() { return Response(); }).schemes({"api_key"}).roles({"read"});
  api.validate();
  // Every role of one requirement
  expectStatus(call(api, Method::GET, "/stock", {{"Authorization", basic("alice:secret:with:colons")}}), Status::OK, "admin");
  expectStatus(call(api, Method::GET, "/stock", {{"Authorization", basic("bob:pwd")}}), Status::FORBIDDEN, "user only");
  expectStatus(call(api, Method::GET, "/stock", {{"X-API-Key", "key-1"}}), Status::FORBIDDEN, "read without write");
  // Schemes
  expectStatus(call(api, Method::GET, "/bearer", {{"Authorization", "Bearer valid-token"}}), Status::OK, "accepted scheme");
  Response other = call(api, Method::GET, "/bearer", {{"Authorization", basic("alice:secret:with:colons")}});
  expectStatus(other, Status::UNAUTHORIZED, "other scheme");
  anch::ut::assertThat(challenges(other) == std::vector<std::string>{"Bearer realm=\"pets\""}, "Challenge of the accepted scheme only");
  Response anonymous = call(api, Method::GET, "/key");
  anch::ut::assertThat(challenges(anonymous) == std::vector<std::string>{"ApiKey name=\"X-API-Key\", in=\"header\""},
		       "API key challenge expected");
  expectStatus(call(api, Method::GET, "/key", {{"x-api-key", " key-1 "}}), Status::OK, "API key");
  Response refused = call(api, Method::GET, "/key", {{"X-API-Key", "key-2"}});
  expectStatus(refused, Status::UNAUTHORIZED, "refused key");
  expectStatus(call(api, Method::GET, "/key", {{"X-API-Key", "key-1"}, {"X-API-Key", "key-1"}}), Status::BAD_REQUEST, "two keys");
  // Query and cookie keys
  for(const auto location : {anch::rest::ApiKeyLocation::QUERY, anch::rest::ApiKeyLocation::COOKIE}) {
    Api other;
    other.security({.authenticators = {std::make_shared<const anch::rest::ApiKeyAuthenticator>("api_key", "key", location,
      [](std::string_view value) -> std::optional<Principal> {
	return value == "k 1" ? std::optional<Principal>(Principal{.name = "k"}) : std::nullopt;
      })}});
    other.get("/", []() { return Response().body(SecurityContext::principal().name); });
    const bool query = location == anch::rest::ApiKeyLocation::QUERY;
    Response ok = query ? call(other, Method::GET, "/?key=k%201")
      : call(other, Method::GET, "/", {{"Cookie", "a=b; key=\"k 1\"; c=d"}});
    anch::ut::assertThat(bodyOf(ok) == "k", "{}: key expected, found {}", query ? "query" : "cookie", anch::rest::code(ok.getStatus()));
    expectStatus(query ? call(other, Method::GET, "/?other=1") : call(other, Method::GET, "/", {{"Cookie", "keys=1"}}),
		 Status::UNAUTHORIZED, "no key");
  }
  // Invalid configurations
  Api unknown;
  unknown.security({.authenticators = {basicAuthenticator()}});
  unknown.get("/", []() { return Response(); }).schemes({"Bearer"});
  try {
    unknown.validate();
    anch::ut::assertTrue(false, "Scheme without authenticator has to be refused");
  } catch(const std::logic_error&) {
    // Expected
  }
  for(auto invalid : {std::function<void()>([]() { Api a; a.get("/", []() { return Response(); }).requirements({{"a"}, {}}); }),
		      std::function<void()>([]() { Api a; a.get("/", []() { return Response(); }).schemes({}); }),
		      std::function<void()>([]() { anch::rest::ApiKeyAuthenticator("api key", "X", anch::rest::ApiKeyLocation::HEADER,
										  [](std::string_view) { return std::optional<Principal>(); }); })}) {
    try {
      invalid();
      anch::ut::assertTrue(false, "Invalid configuration has to be refused");
    } catch(const std::invalid_argument&) {
      // Expected
    }
  }
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH REST security unit tests")
    .description("Test AnCH REST server authentication and access rules")
    .add("basic", testBasic)
    .add("bearer", testBearer)
    .add("access-rules", testAccessRules)
    .add("context", testContext)
    .add("configuration", testConfiguration)
    .add("requirements", testRequirements)
    ;
}

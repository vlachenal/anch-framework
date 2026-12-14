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
#include "rest/jwks.hpp"
#include "rest/jwtAuthenticator.hpp"
#include "rest/client.hpp"
#include "rest/httpError.hpp"
#include "rest/transport.hpp"

#include <chrono>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "crypto/secretKey.hpp"
#include "crypto/keys.hpp"
#include "jwt/jwk.hpp"
#include "jwt/keySet.hpp"
#include "jwt/signer.hpp"
#include "jwt/verifier.hpp"

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::jwt::Algorithm;
using anch::jwt::Claims;
using anch::jwt::Signer;
using anch::jwt::SigningKey;
using anch::jwt::Verified;
using anch::jwt::Verifier;
using anch::jwt::VerificationKey;
using anch::rest::Api;
using anch::rest::JwtAuthenticator;
using anch::rest::JwtAuthenticatorOptions;
using anch::rest::Method;
using anch::rest::Request;
using anch::rest::Response;
using anch::rest::SecurityContext;
using anch::rest::Status;

// Helpers +
namespace {

  const std::int64_t NOW = 1'800'000'000;

  std::shared_ptr<const anch::crypto::SecretKey>
  secret() {
    static std::shared_ptr<const anch::crypto::SecretKey> key = std::make_shared<const anch::crypto::SecretKey>(std::size_t{32});
    return key;
  }

  Verifier
  verifier() {
    return Verifier({VerificationKey::hmac(Algorithm::HS256, secret())},
		    {.issuer = "https://issuer.example.com",
		     .clock = []() { return std::chrono::system_clock::time_point(std::chrono::seconds(NOW)); }});
  }

  std::string
  token(std::string_view custom, std::int64_t expiration = NOW + 300, std::string issuer = "https://issuer.example.com") {
    Signer signer(SigningKey::hmac(Algorithm::HS256, secret()));
    Claims claims;
    claims.issuer = std::move(issuer);
    claims.subject = "alice";
    claims.expiration = expiration;
    return signer.signJson(claims, custom);
  }

  std::string
  bodyOf(const Response& response) {
    std::ostringstream out;
    response.writeBody(out);
    return out.str();
  }

  Response
  call(Api& api, std::string_view target, const std::string& jwt) {
    Request request(Method::GET, target);
    request.getHeaders().set("Authorization", "Bearer " + jwt);
    return api.handle(request);
  }

  Api
  api(const JwtAuthenticatorOptions& options) {
    Api api;
    api.security({.authenticators = {std::make_shared<const JwtAuthenticator>(verifier(), options)}});
    api.get("/roles", []() {
      std::string roles;
      for(const std::string& role : SecurityContext::principal().roles) {
	roles += role + ';';
      }
      const Verified* verified = SecurityContext::details<Verified>();
      return Response().body(SecurityContext::principal().name + ' ' + roles + ' '
			     + (verified == nullptr ? std::string("?") : verified->header.algorithm));
    });
    api.get("/admin", []() { return Response(); }).roles({"admin"});
    return api;
  }

  void
  expectBody(Api& api, const std::string& jwt, std::string_view expected) {
    Response response = call(api, "/roles", jwt);
    anch::ut::assertThat(response.getStatus() == Status::OK && bodyOf(response) == expected, "Expected '{}', found {} '{}'",
			 expected, anch::rest::code(response.getStatus()), bodyOf(response));
  }

  void
  expectRefused(Api& api, const std::string& jwt, std::string_view what) {
    Response response = call(api, "/roles", jwt);
    anch::ut::assertThat(response.getStatus() == Status::UNAUTHORIZED, "{}: expected 401, found {}", what,
			 anch::rest::code(response.getStatus()));
    anch::ut::assertThat(response.getHeaders().get("WWW-Authenticate") == "Bearer realm=\"api\", error=\"invalid_token\"",
			 "{}: unexpected challenge", what);
  }

}
// Helpers -

void
testRoles() {
  Api roles = api({});
  expectBody(roles, token(R"({"roles":["admin","user"],"other":{"roles":["x"]}})"), "alice admin;user; HS256");
  expectBody(roles, token(R"({"roles":null})"), "alice  HS256");
  expectBody(roles, token("{}"), "alice  HS256");
  anch::ut::assertTrue(call(roles, "/admin", token(R"({"roles":["admin"]})")).getStatus() == Status::OK, "admin expected");
  anch::ut::assertTrue(call(roles, "/admin", token(R"({"roles":["user"]})")).getStatus() == Status::FORBIDDEN, "403 expected");
  // Scopes
  Api scopes = api({.rolesClaim = "scope"});
  expectBody(scopes, token(R"({"scope":"read:pets  write:pets "})"), "alice read:pets;write:pets; HS256");
  // Nested claim
  Api nested = api({.rolesClaim = "realm_access.roles"});
  expectBody(nested, token(R"({"roles":["no"],"realm_access":{"other":1,"roles":["admin"]}})"), "alice admin; HS256");
  expectBody(nested, token(R"({"realm_access":null})"), "alice  HS256");
  // No roles claim
  Api none = api({.rolesClaim = ""});
  expectBody(none, token(R"({"roles":["admin"]})"), "alice  HS256");
}

void
testRefused() {
  Api roles = api({});
  expectRefused(roles, token("{}", NOW - 3600), "expired");
  expectRefused(roles, token("{}", NOW + 300, "https://evil.example.com"), "issuer");
  std::string tampered = token(R"({"roles":["user"]})");
  tampered[tampered.find('.') + 2] ^= 1;
  expectRefused(roles, tampered, "tampered");
  expectRefused(roles, token(R"({"roles":"admin"})").substr(1), "malformed");
  expectRefused(roles, token(R"({"roles":[1]})"), "roles of numbers");
  expectRefused(roles, token(R"({"roles":{"admin":true}})"), "roles object");
  expectRefused(roles, token(R"({"roles":[null]})"), "null role");
  Api nested = api({.rolesClaim = "realm_access.roles"});
  expectRefused(nested, token(R"({"realm_access":["admin"]})"), "nested claim not an object");
  for(const char* claim : {".roles", "a..b", "roles."}) {
    try {
      JwtAuthenticator authenticator(verifier(), {.rolesClaim = claim});
      anch::ut::assertThat(false, "Roles claim '{}' has to be refused", claim);
    } catch(const std::invalid_argument&) {
      // Expected
    }
  }
}

void
testJwks() {
  // Issuer: JWK set published by an API
  const SigningKey key = SigningKey::asymmetric(Algorithm::EDDSA, anch::crypto::PrivateKey<>::generate(anch::crypto::KeyType::ED25519), "k1");
  std::string cacheControl = "public, max-age=600";
  int reads = 0;
  Api issuer;
  issuer.get("/.well-known/jwks.json", [&]() {
    ++reads;
    return Response().contentType("application/jwk-set+json").header("Cache-Control", cacheControl)
      .body(anch::jwt::writeJwks({key.verificationKey()}));
  });
  issuer.get("/missing", []() { return Response(Status::NOT_FOUND); });
  /*! Transport which calls the issuer API directly */
  class ApiTransport: public anch::rest::Transport {
  public:
    Api& api;
    explicit ApiTransport(Api& target): api(target) {
    }
    Response send(const std::string& url, const Request& request) override {
      Request copy(request.getMethod(), std::string_view(url).substr(std::string_view("http://issuer").size()));
      copy.getHeaders() = request.getHeaders();
      return api.handle(copy);
    }
  };
  auto client = std::make_shared<anch::rest::Client>(std::make_unique<ApiTransport>(issuer), "http://issuer");
  // Cache-Control max-age and no-store
  anch::jwt::JwksFetcher fetcher = anch::rest::jwksFetcher(client, "/.well-known/jwks.json");
  anch::jwt::JwksDocument document = fetcher();
  anch::ut::assertThat(document.maxAge == std::chrono::seconds(600) && anch::jwt::readJwks(document.json).size() == 1,
		       "Unexpected document");
  cacheControl = "no-store";
  anch::ut::assertTrue(fetcher().maxAge == std::chrono::seconds(0), "no-store expected");
  cacheControl = "max-age=abc";
  anch::ut::assertTrue(!fetcher().maxAge.has_value(), "Invalid max-age has to be ignored");
  try {
    anch::rest::jwksFetcher(client, "/missing")();
    anch::ut::assertTrue(false, "404 has to be refused");
  } catch(const anch::rest::HttpError& error) {
    anch::ut::assertTrue(error.getStatus() == Status::NOT_FOUND, "404 expected");
  }
  // Bearer authentication with the JWK set of the issuer
  cacheControl = "max-age=600";
  reads = 0;
  Api api;
  api.security({.authenticators = {std::make_shared<const JwtAuthenticator>(
	Verifier(std::make_shared<const anch::jwt::RemoteKeySet>(anch::rest::jwksFetcher(client, "/.well-known/jwks.json"))))}});
  api.get("/me", []() { return Response().body(SecurityContext::principal().name); });
  Claims claims;
  claims.subject = "alice";
  claims.expiration = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count() + 300;
  const std::string jwt = Signer(key).sign(claims);
  for(int i = 0 ; i < 3 ; ++i) {
    Response response = call(api, "/me", jwt);
    anch::ut::assertThat(bodyOf(response) == "alice", "Unexpected response {}", anch::rest::code(response.getStatus()));
  }
  anch::ut::assertThat(reads == 1, "JWK set has to be cached, found {} reads", reads);
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH REST JWT authentication unit tests")
    .description("Test AnCH REST JWT Bearer authenticator")
    .add("roles", testRoles)
    .add("refused", testRefused)
    .add("jwks", testJwks)
    ;
}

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
// Example OpenID Connect provider (examples/oidc) with the OAuth 2.0 client
#include "oidc/apiTransport.hpp"
#include "oidc/oidcProvider.hpp"

#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "jwt/jwk.hpp"
#include "jwt/verifier.hpp"
#include "rest/auth.hpp"
#include "rest/client.hpp"
#include "rest/form.hpp"
#include "rest/formCodec.hpp"
#include "rest/jwks.hpp"
#include "rest/oauth2/error.hpp"
#include "rest/oauth2/metadata.hpp"
#include "rest/oauth2/pkce.hpp"
#include "rest/oauth2/tokenClient.hpp"

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::rest::Client;
using anch::rest::Form;
using anch::rest::FormUrlEncoded;
using anch::rest::Request;
using anch::rest::Response;
using anch::rest::Status;
using anch::rest::oauth2::OAuth2Error;
using anch::rest::oauth2::ProviderMetadata;
using anch::rest::oauth2::TokenClient;
using anch::rest::oauth2::TokenResponse;

using Parameters = std::map<std::string, std::string>;

// Helpers +
namespace {

  const std::string ISSUER = "https://idp.example.com/oidc";
  const std::string CALLBACK = "https://app.example.com/callback?tenant=1";

  std::chrono::system_clock::time_point currentTime = std::chrono::system_clock::now();
  std::shared_ptr<oidc::MemoryUsers> users;
  std::unique_ptr<anch::rest::Api> api;
  anch::rest::oauth2::ClientFactory factory;
  ProviderMetadata metadata;
  std::string verifier;

  void
  startup() {
    users = std::make_shared<oidc::MemoryUsers>();
    users->add("alice", "wonderland", {.subject = "u-1", .name = "Alice <Liddell>", .email = "alice@example.com", .roles = {"admin"}});
    auto clients = std::make_shared<oidc::MemoryClients>(std::vector<oidc::Client>{
	{.id = "web", .secret = "web:s3cr3t", .redirectUris = {CALLBACK}, .scopes = {"openid", "profile", "offline_access", "api"},
	 .service = true},
	{.id = "spa", .redirectUris = {"https://spa.example.com/"}, .scopes = {"openid"}, .service = true}});
    api = oidc::makeApi({.issuer = ISSUER, .audience = "https://api.example.com", .clock = []() { return currentTime; }}, users, clients);
    factory = [](const std::string& baseUrl) {
      return std::make_shared<Client>(std::make_unique<ApiTransport>(*api), baseUrl);
    };
    metadata = anch::rest::oauth2::discover(factory, ISSUER);
    verifier = anch::rest::oauth2::randomText();
  }

  Parameters
  authorization() {
    return {{"response_type", "code"}, {"client_id", "web"}, {"redirect_uri", CALLBACK}, {"scope", "openid profile offline_access"},
	    {"state", "s&1"}, {"nonce", "n1"}, {"code_challenge", anch::rest::oauth2::codeChallenge(verifier)},
	    {"code_challenge_method", "S256"}};
  }

  Parameters
  changed(const std::string& name, const std::string& value) {
    Parameters parameters = authorization();
    parameters[name] = value;
    return parameters;
  }

  Response
  page(const Parameters& parameters) {
    auto call = factory("https://idp.example.com")->get("/oidc/authorize");
    for(const auto& [name, value] : parameters) {
      call.query(name, value);
    }
    // The client of the factory is destroyed with the call: the request is handled here
    return api->handle(call.getRequest());
  }

  std::string
  between(const std::string& text, std::string_view start, std::string_view end) {
    const std::size_t pos = text.find(start);
    if(pos == std::string::npos) {
      return std::string();
    }
    return text.substr(pos + start.size(), text.find(end, pos + start.size()) - pos - start.size());
  }

  /*! Post the login form, as a browser */
  Response
  login(const Parameters& parameters, const std::string& password = "wonderland", bool withCookie = true) {
    const Response form = page(authorization());
    const std::string csrf = between(form.content(), "name=\"csrf\" value=\"", "\"");
    const std::string cookie = between(std::string(form.getHeaders().get("Set-Cookie").value_or("")), "", ";");
    Form fields;
    fields.add("csrf", csrf).add("login", std::string("alice")).add("password", password);
    for(const auto& [name, value] : parameters) {
      fields.add(name, value);
    }
    std::ostringstream body;
    FormUrlEncoded::serialize(fields, body);
    Request request(anch::rest::Method::POST, "/oidc/authorize");
    request.getHeaders().set("Content-Type", "application/x-www-form-urlencoded");
    if(withCookie) {
      request.getHeaders().set("Cookie", "other=1; " + cookie);
    }
    request.setBody(body.str());
    return api->handle(request);
  }

  std::string
  location(const Response& response) {
    anch::ut::assertThat(response.getStatus() == Status::SEE_OTHER, "Redirection is expected, found {}",
			 anch::rest::code(response.getStatus()));
    return std::string(response.getHeaders().get("Location").value_or(""));
  }

  std::string
  newCode(const Parameters& parameters = authorization()) {
    const std::string code = between(location(login(parameters)) + '&', "code=", "&");
    anch::ut::assertTrue(code.size() == 43, "Unexpected code");
    return code;
  }

  TokenClient
  web() {
    return TokenClient(factory, metadata.tokenEndpoint, {.id = "web", .secret = "web:s3cr3t"});
  }

  void
  expectRefused(std::string_view code, const std::function<void()>& call, std::string_view what) {
    try {
      call();
    } catch(const OAuth2Error& error) {
      anch::ut::assertThat(error.getCode() == code, "{}: expected {}, found '{}'", what, code, error.what());
      return;
    }
    anch::ut::assertThat(false, "{}: an error is expected", what);
  }

  Response
  userinfo(const std::string& token) {
    Request request(anch::rest::Method::GET, "/oidc/userinfo");
    request.getHeaders().set("Authorization", "Bearer " + token);
    return api->handle(request);
  }

  anch::jwt::Verifier
  tokens(const std::string& audience) {
    std::shared_ptr<Client> client = factory("https://idp.example.com");
    return anch::jwt::Verifier(std::make_shared<const anch::jwt::RemoteKeySet>(anch::rest::jwksFetcher(client, "/oidc/jwks")),
			       {.issuer = ISSUER, .audiences = {audience}, .clock = []() { return currentTime; }});
  }

}
// Helpers -

void
testLogin() {
  const Response form = page(authorization());
  anch::ut::assertTrue(form.getStatus() == Status::OK && form.getHeaders().get("X-Frame-Options") == "DENY", "Login page is expected");
  anch::ut::assertTrue(form.getHeaders().get("Set-Cookie")->find("Max-Age=600; Secure; HttpOnly; SameSite=Strict") != std::string_view::npos, "Cookie");
  anch::ut::assertTrue(form.content().find("value=\"s&amp;1\"") != std::string::npos, "State is escaped");
  const Response logged = login(authorization());
  anch::ut::assertTrue(logged.getHeaders().get("Set-Cookie").value_or("").starts_with("oidc_csrf=; Path=/oidc/authorize; Max-Age=0;"),
		       "Cookie is removed");
  const std::string target = location(logged);
  anch::ut::assertThat(target.starts_with(CALLBACK + "&code=") && target.ends_with("&state=s%261&iss=https%3A%2F%2Fidp.example.com%2Foidc"),
		       "Unexpected redirection {}", target);
  const TokenResponse response = web().exchange(newCode(), CALLBACK, verifier);
  anch::ut::assertTrue(response.expiresIn == 300 && response.refreshToken && response.idToken, "Tokens are expected");
  // ID token
  const anch::jwt::Verified id = tokens("web").check(*response.idToken);
  anch::ut::assertTrue(id.claims.subject == "u-1", "Subject");
  anch::ut::assertThat(id.payload.find(R"("nonce":"n1")") != std::string::npos && id.payload.find(R"("name":"Alice <Liddell>")") != std::string::npos
		       && id.payload.find("email") == std::string::npos && id.payload.find(R"("roles":["admin"])") != std::string::npos,
		       "Unexpected ID token {}", id.payload);
  // Access token: for the API, and user information
  const anch::jwt::Verified access = tokens("https://api.example.com").check(response.accessToken);
  anch::ut::assertThat(access.payload.find(R"("client_id":"web")") != std::string::npos, "Unexpected access token {}", access.payload);
  const Response info = userinfo(response.accessToken);
  anch::ut::assertThat(info.content() == R"({"sub":"u-1","name":"Alice <Liddell>","roles":["admin"]})", "Unexpected information {}", info.content());
  anch::ut::assertTrue(userinfo(*response.idToken).getStatus() == Status::UNAUTHORIZED, "An ID token is not an access token");
}

void
testAuthorizationRefused() {
  // Never redirected
  for(const Parameters& parameters : {changed("client_id", "unknown"), changed("redirect_uri", "https://evil.example.com/"),
				      changed("redirect_uri", CALLBACK + "/.."), changed("redirect_uri", ""), Parameters()}) {
    const Response response = page(parameters);
    anch::ut::assertTrue(response.getStatus() == Status::BAD_REQUEST && !response.getHeaders().has("Location"), "Redirection to an unknown URI");
    anch::ut::assertTrue(login(parameters).getStatus() == Status::BAD_REQUEST, "Form with an unknown URI");
  }
  // Errors sent to the client
  for(const auto& [name, value, error] : std::vector<std::tuple<std::string, std::string, std::string>>{
      {"response_type", "token", "unsupported_response_type"}, {"code_challenge_method", "plain", "invalid_request"},
      {"code_challenge", "", "invalid_request"}, {"scope", "profile", "invalid_scope"}, {"scope", "openid admin", "invalid_scope"}}) {
    for(const Response& response : {page(changed(name, value)), login(changed(name, value))}) {
      const std::string target = location(response);
      anch::ut::assertThat(target.starts_with(CALLBACK + "&error=" + error + '&') && target.find("state=s%261") != std::string::npos,
			   "Unexpected redirection {}", target);
    }
  }
  // Password and CSRF
  const Response refused = login(authorization(), "\"><script>");
  anch::ut::assertTrue(refused.getStatus() == Status::UNAUTHORIZED && refused.content().find("<script>") == std::string::npos, "Wrong password");
  anch::ut::assertTrue(login(authorization(), "wonderland", false).getStatus() == Status::BAD_REQUEST, "Form without cookie");
  anch::ut::assertTrue(page(changed("state", "\"><script>")).content().find("<script>") == std::string::npos, "State is not escaped");
}

void
testCodes() {
  const std::string code = newCode();
  web().exchange(code, CALLBACK, verifier);
  expectRefused("invalid_grant", [&]() { web().exchange(code, CALLBACK, verifier); }, "Code used twice");
  expectRefused("invalid_grant", []() { web().exchange(newCode(), CALLBACK, "other"); }, "Other verifier");
  expectRefused("invalid_grant", []() { web().exchange(newCode(), CALLBACK, ""); }, "No verifier");
  expectRefused("invalid_grant", []() { web().exchange(newCode(), "https://app.example.com/", verifier); }, "Other redirection URI");
  expectRefused("invalid_grant", []() {
    TokenClient(factory, metadata.tokenEndpoint, {.id = "spa"}).exchange(newCode(), CALLBACK, verifier);
  }, "Code of another client");
  const std::string late = newCode();
  currentTime += std::chrono::seconds(60);
  expectRefused("invalid_grant", [&]() { web().exchange(late, CALLBACK, verifier); }, "Expired code");
  expectRefused("invalid_grant", []() { web().refresh(newCode()); }, "Code as refresh token");
}

void
testRefresh() {
  const TokenResponse first = web().exchange(newCode(), CALLBACK, verifier);
  const TokenResponse second = web().refresh(*first.refreshToken);
  anch::ut::assertTrue(second.refreshToken && *second.refreshToken != *first.refreshToken, "Refresh token is replaced");
  anch::ut::assertTrue(tokens("web").check(*second.idToken).payload.find("nonce") == std::string::npos, "No nonce after a refresh");
  expectRefused("invalid_grant", [&]() { web().refresh(*first.refreshToken); }, "Refresh token used twice");
  // User removed
  std::shared_ptr<oidc::MemoryUsers> current = users;
  current->add("alice", "wonderland", {.subject = "u-2", .name = "Other", .email = ""});
  expectRefused("invalid_grant", [&]() { web().refresh(*second.refreshToken); }, "Unknown user");
  anch::ut::assertTrue(userinfo(second.accessToken).getStatus() == Status::FORBIDDEN, "Unknown user information");
  current->add("alice", "wonderland", {.subject = "u-1", .name = "Alice", .email = ""});
  // No offline_access: no refresh token
  anch::ut::assertTrue(!web().exchange(newCode(changed("scope", "openid")), CALLBACK, verifier).refreshToken, "Unexpected refresh token");
}

void
testClients() {
  const TokenResponse token = web().clientCredentials("api");
  anch::ut::assertTrue(!token.refreshToken && !token.idToken && token.scope == "api", "Access token only");
  anch::ut::assertTrue(userinfo(token.accessToken).getStatus() == Status::FORBIDDEN, "No user");
  expectRefused("invalid_scope", []() { web().clientCredentials("openid"); }, "User scope");
  expectRefused("invalid_scope", []() { web().clientCredentials("admin"); }, "Unknown scope");
  const auto client = [](const std::string& id, const std::string& secret) {
    return TokenClient(factory, metadata.tokenEndpoint, {.id = id, .secret = secret});
  };
  expectRefused("invalid_client", [&]() { client("web", "other").clientCredentials(); }, "Wrong secret");
  expectRefused("invalid_client", [&]() { client("web", "").clientCredentials(); }, "No secret");
  expectRefused("invalid_client", [&]() { client("unknown", "").clientCredentials(); }, "Unknown client");
  expectRefused("unauthorized_client", [&]() { client("spa", "").clientCredentials(); }, "Public client");
  static_cast<void>(TokenClient(factory, metadata.tokenEndpoint, {.id = "web", .secret = "web:s3cr3t",
	.authentication = anch::rest::oauth2::ClientAuthentication::POST}).clientCredentials());
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH REST example OpenID Connect provider tests")
    .description("Test login, codes, refresh tokens and clients of the example provider with the OAuth 2.0 client")
    .initialize(startup)
    .add("login", testLogin)
    .add("authorization-refused", testAuthorizationRefused)
    .add("codes", testCodes)
    .add("refresh", testRefresh)
    .add("clients", testClients);
}

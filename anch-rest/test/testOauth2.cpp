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
#include "rest/oauth2/error.hpp"
#include "rest/oauth2/metadata.hpp"
#include "rest/oauth2/pkce.hpp"
#include "rest/oauth2/tokenClient.hpp"
#include "rest/oauth2/tokenProvider.hpp"

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "crypto/b2t/base64.hpp"
#include "rest/client.hpp"
#include "rest/transport.hpp"

#include "ut/assert.hpp"
#include "ut/threadErrors.hpp"
#include "ut/unit.hpp"

using anch::rest::Client;
using anch::rest::Request;
using anch::rest::Response;
using anch::rest::Status;
using anch::rest::oauth2::ClientAuthentication;
using anch::rest::oauth2::ClientFactory;
using anch::rest::oauth2::OAuth2Error;
using anch::rest::oauth2::ProviderMetadata;
using anch::rest::oauth2::TokenClient;
using anch::rest::oauth2::TokenProviderOptions;
using anch::rest::oauth2::TokenResponse;

// Helpers +
namespace {

  /*! Request received by the server */
  struct Received {
    std::string url;
    std::string authorization;
    std::string body;
  };

  using Server = std::function<Response(const Received&)>;

  class ServerTransport: public anch::rest::Transport {
  private:
    Server _server;

  public:
    explicit ServerTransport(Server server): _server(std::move(server)) {}

    virtual Response
    send(const std::string& url, const Request& request) override {
      Received received{url, std::string(request.getHeaders().get("Authorization").value_or("")), ""};
      if(request.hasBody()) {
	std::ostringstream out;
	out << request.getBody().rdbuf();
	received.body = out.str();
      }
      return _server(received);
    }
  };

  ClientFactory
  factory(const Server& server) {
    return [server](const std::string& baseUrl) {
      return std::make_shared<Client>(std::make_unique<ServerTransport>(server), baseUrl);
    };
  }

  Response
  json(std::string body, Status status = Status::OK) {
    return Response(status).contentType("application/json").body(std::move(body));
  }

  template<typename E>
  std::string
  expectError(const std::function<void()>& call, std::string_view what) {
    try {
      call();
    } catch(const E& error) {
      return error.what();
    }
    anch::ut::assertThat(false, "{}: an error is expected", what);
    return std::string();
  }

  void
  expectEquals(std::string_view found, std::string_view expected, std::string_view what) {
    anch::ut::assertThat(found == expected, "{}: expected '{}', found '{}'", what, expected, found);
  }

}
// Helpers -

void
testUrls() {
  using anch::rest::oauth2::splitUrl;
  anch::ut::assertTrue(splitUrl("https://idp.example.com") == std::pair<std::string, std::string>("https://idp.example.com", "/"), "No path");
  anch::ut::assertTrue(splitUrl("https://idp.example.com:8443/a/token?x=1")
		       == std::pair<std::string, std::string>("https://idp.example.com:8443", "/a/token?x=1"), "Port, path and query");
  anch::ut::assertTrue(splitUrl("https://idp?x=1").second == "/?x=1", "Query without path");
  for(const std::string url : {"http://localhost:8080/a", "http://127.0.0.1/a", "http://127.1.2.3:80/a", "http://[::1]:80/a"}) {
    static_cast<void>(splitUrl(url));
  }
  for(const std::string url : {"http://idp.example.com/a", "http://127.0.0.1.example.com/", "http://localhost.example.com/",
			       "http://localhost@example.com/", "http://[::1].example.com/", "http://[::2]/", "https://user:pwd@idp/",
			       "ftp://idp/", "idp/token", "https://", "https:///token", "https://:80/", "https://idp/#f", "https://idp/a b",
			       "https://idp/\r\nX: y", "https://idp/{id}", "https://idp\\@example.com/", ""}) {
    expectError<std::invalid_argument>([&url]() { splitUrl(url); }, url);
  }
  static_cast<void>(splitUrl("http://idp.example.com/a", {.allowHttp = true}));
}

void
testDiscover() {
  std::string document = R"({"issuer":"https://idp.example.com/a","token_endpoint":"https://api.example.com/token",
    "authorization_endpoint":"https://idp.example.com/a/authorize","jwks_uri":"https://idp.example.com/a/jwks",
    "other":{"nested":[1,{"a":true}]},"scopes_supported":["openid"]})";
  Status status = Status::OK;
  std::string url;
  const ClientFactory clients = factory([&](const Received& received) {
    url = received.url;
    return json(document, status);
  });
  const ProviderMetadata metadata = anch::rest::oauth2::discover(clients, "https://idp.example.com/a");
  expectEquals(url, "https://idp.example.com/a/.well-known/openid-configuration", "Document");
  expectEquals(metadata.tokenEndpoint, "https://api.example.com/token", "Token endpoint");
  expectEquals(metadata.authorizationEndpoint.value_or(""), "https://idp.example.com/a/authorize", "Authorization endpoint");
  anch::ut::assertTrue(!metadata.userinfoEndpoint, "No user information endpoint");
  const auto refused = [&clients](std::string_view what) {
    return expectError<OAuth2Error>([&clients]() { anch::rest::oauth2::discover(clients, "https://idp.example.com/a"); }, what);
  };
  document = R"({"issuer":"https://evil.example.com","token_endpoint":"https://api.example.com/token"})";
  anch::ut::assertTrue(refused("Other issuer").find("evil.example.com") != std::string::npos, "Issuer in the message");
  document = R"({"issuer":"https://idp.example.com/a/","token_endpoint":"https://api.example.com/token"})";
  refused("Issuer with a trailing slash");
  document = R"({"issuer":"https://idp.example.com/a","token_endpoint":"http://api.example.com/token"})";
  anch::ut::assertTrue(refused("http endpoint").find("token_endpoint") != std::string::npos, "Endpoint in the message");
  document = R"({"issuer":"https://idp.example.com/a","token_endpoint":"https://a/t","jwks_uri":"http://a/jwks"})";
  refused("http keys");
  document = R"({"issuer":"https://idp.example.com/a"})";
  refused("No token endpoint");
  document = "<html>";
  refused("Not JSON");
  status = Status::NOT_FOUND;
  refused("404");
  expectError<std::invalid_argument>([&clients]() { anch::rest::oauth2::discover(clients, "http://idp.example.com"); }, "http issuer");
  // Issuer with a trailing slash: it is not doubled
  status = Status::OK;
  document = R"({"issuer":"https://idp.example.com/","token_endpoint":"https://idp.example.com/token"})";
  static_cast<void>(anch::rest::oauth2::discover(clients, "https://idp.example.com/"));
  expectEquals(url, "https://idp.example.com/.well-known/openid-configuration", "Trailing slash");
}

void
testTokenRequests() {
  std::vector<Received> requests;
  const ClientFactory clients = factory([&requests](const Received& received) {
    requests.push_back(received);
    return json(R"({"access_token":"at","token_type":"bearer","expires_in":300,"refresh_token":"rt","id_token":"it","scope":"a b"})");
  });
  const std::string endpoint = "https://idp.example.com/token?tenant=1";
  // Identifier and secret are form encoded before base64
  const TokenClient basic(clients, endpoint, {.id = "my:app", .secret = "p@ss %é"});
  const TokenResponse tokens = basic.clientCredentials("read write", {{"audience", "https://api"}});
  expectEquals(requests[0].url, endpoint, "URL");
  expectEquals(requests[0].authorization, "Basic " + anch::crypto::Base64::encode(std::string("my%3Aapp:p%40ss+%25%C3%A9")), "Basic");
  expectEquals(requests[0].body, "grant_type=client_credentials&scope=read+write&audience=https%3A%2F%2Fapi", "Client credentials");
  expectEquals(tokens.accessToken + ' ' + *tokens.refreshToken + ' ' + *tokens.idToken + ' ' + *tokens.scope, "at rt it a b", "Tokens");
  anch::ut::assertTrue(tokens.expiresIn == 300, "Lifetime");
  const TokenClient post(clients, endpoint, {.id = "app", .secret = "s&t", .authentication = ClientAuthentication::POST});
  post.refresh("r+t");
  expectEquals(requests[1].body, "grant_type=refresh_token&refresh_token=r%2Bt&client_id=app&client_secret=s%26t", "Refresh");
  expectEquals(requests[1].authorization, "", "No Basic with client_secret_post");
  const TokenClient publicClient(clients, endpoint, {.id = "spa"});
  publicClient.exchange("c1", "https://app/cb", "v1");
  expectEquals(requests[2].body, "grant_type=authorization_code&code=c1&redirect_uri=https%3A%2F%2Fapp%2Fcb&code_verifier=v1&client_id=spa",
	       "Code");
  expectEquals(requests[2].authorization, "", "Public client");
  expectError<std::invalid_argument>([&]() { TokenClient(clients, endpoint, {.id = ""}); }, "No identifier");
  expectError<std::invalid_argument>([&]() { TokenClient(clients, "http://idp.example.com/token", {.id = "a"}); }, "http");
  // PKCE: RFC 7636 appendix B
  expectEquals(anch::rest::oauth2::codeChallenge("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk"), "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM",
	       "Code challenge");
  anch::ut::assertTrue(anch::rest::oauth2::randomText().size() == 43
		       && anch::rest::oauth2::randomText() != anch::rest::oauth2::randomText(), "Random texts");
}

void
testTokenErrors() {
  std::string body;
  Status status = Status::BAD_REQUEST;
  const TokenClient client(factory([&](const Received&) { return json(body, status); }), "https://idp.example.com/token",
			   {.id = "app", .secret = "s3cr3t"});
  const auto call = [&client]() { client.clientCredentials(); };
  body = "{\"error\":\"invalid_client\",\"error_description\":\"Unknown\\nclient\"}";
  try {
    call();
    anch::ut::assertTrue(false, "An error is expected");
  } catch(const OAuth2Error& error) {
    expectEquals(error.getCode(), "invalid_client", "Code");
    expectEquals(error.what(), "OAuth 2.0 error invalid_client: Unknown client", "Message");
  }
  body = "Bad gateway";
  status = Status::BAD_GATEWAY;
  anch::ut::assertTrue(expectError<OAuth2Error>(call, "502").find("502") != std::string::npos, "Status in the message");
  status = Status::FOUND;
  expectError<OAuth2Error>(call, "Redirection");
  status = Status::OK;
  // Messages do not quote the answer: it can contain a token
  for(const std::string invalid : {R"({"access_token":"SENSITIVE)", R"({"access_token":"SENSITIVE","token_type":"Bearer","expires_in":"x"})",
				   R"({"access_token":"SENSITIVE","token_type":"mac"})", R"({"access_token":"SENSITIVE"})",
				   R"({"access_token":"","token_type":"Bearer"})", R"(["SENSITIVE"])", ""}) {
    body = invalid;
    const std::string message = expectError<OAuth2Error>(call, invalid);
    anch::ut::assertThat(message.find("SENSITIVE") == std::string::npos && message.find("s3cr3t") == std::string::npos, "Leak: {}", message);
  }
}

void
testProvider() {
  std::chrono::steady_clock::time_point time{std::chrono::hours(1)};
  int count = 0;
  bool available = true;
  std::string lifetime = ",\"expires_in\":100";
  const TokenClient client(factory([&](const Received& received) {
    ++count;
    if(!available) {
      return json(R"({"error":"temporarily_unavailable"})", Status::SERVICE_UNAVAILABLE);
    }
    anch::ut::assertTrue(received.body.find("scope=read") != std::string::npos, "Scopes");
    return json("{\"access_token\":\"t" + std::to_string(count) + "\",\"token_type\":\"Bearer\"" + lifetime + '}');
  }), "https://idp.example.com/token", {.id = "app", .secret = "s"});
  TokenProviderOptions options{.scopes = "read", .clock = [&time]() { return time; }};
  const std::shared_ptr<anch::rest::RenewableToken> token = anch::rest::oauth2::clientCredentialsProvider(client, options);
  const auto advance = [&time](int seconds) { time += std::chrono::seconds(seconds); };
  expectEquals(token->get(), "t1", "First token");
  advance(69);
  expectEquals(token->get(), "t1", "Cached");
  advance(1);
  expectEquals(token->get(), "t2", "Renewed before its expiration");
  // Server unavailable: current token until its expiration, attempts are spaced
  available = false;
  advance(70);
  expectEquals(token->get(), "t2", "Renewal failed");
  advance(4);
  expectEquals(token->get(), "t2", "No attempt");
  anch::ut::assertThat(count == 3, "3 requests are expected, found {}", count);
  advance(1);
  expectEquals(token->get(), "t2", "Second attempt");
  anch::ut::assertThat(count == 4, "4 requests are expected, found {}", count);
  advance(25);
  expectError<OAuth2Error>([&token]() { token->get(); }, "Expired token");
  expectError<OAuth2Error>([&token]() { token->get(); }, "Same error");
  anch::ut::assertThat(count == 5, "5 requests are expected, found {}", count);
  available = true;
  advance(5);
  expectEquals(token->get(), "t6", "Server is back");
  // Short lifetime: renewed at half of it
  lifetime = ",\"expires_in\":10";
  advance(100);
  expectEquals(token->get(), "t7", "Short token");
  advance(4);
  expectEquals(token->get(), "t7", "Short token is cached");
  advance(1);
  expectEquals(token->get(), "t8", "Short token is renewed");
  // No lifetime: default one ; huge and negative ones
  lifetime = "";
  advance(10);
  expectEquals(token->get(), "t9", "Default lifetime");
  advance(269);
  expectEquals(token->get(), "t9", "Default lifetime is 5 minutes");
  lifetime = ",\"expires_in\":9223372036854775807";
  advance(1);
  expectEquals(token->get(), "t10", "Huge lifetime");
  expectEquals(token->get(), "t10", "Huge lifetime is cached");
  lifetime = ",\"expires_in\":-1";
  const std::shared_ptr<anch::rest::RenewableToken> other = anch::rest::oauth2::clientCredentialsProvider(client, options);
  expectEquals(other->get(), "t11", "Negative lifetime");
  expectEquals(other->get(), "t12", "Negative lifetime is not cached");
  options.margin = std::chrono::seconds(-1);
  expectError<std::invalid_argument>([&]() { anch::rest::oauth2::clientCredentialsProvider(client, options); }, "Negative margin");
}

void
testProviderRefused() {
  std::chrono::steady_clock::time_point time{std::chrono::hours(1)};
  int count = 0;
  bool available = true;
  std::function<void()> during;
  const TokenClient client(factory([&](const Received&) {
    ++count;
    if(during) {
      during();
    }
    return available ? json("{\"access_token\":\"t" + std::to_string(count) + "\",\"token_type\":\"Bearer\",\"expires_in\":100}")
      : json("", Status::BAD_GATEWAY);
  }), "https://idp.example.com/token", {.id = "app", .secret = "s"});
  const std::shared_ptr<anch::rest::RenewableToken> token =
    anch::rest::oauth2::clientCredentialsProvider(client, {.clock = [&time]() { return time; }});
  const auto advance = [&time](int seconds) { time += std::chrono::seconds(seconds); };
  token->invalidate("");
  expectEquals(token->get(), "t1", "First token");
  // Just requested: a service which refuses every token does not make each call request another one
  advance(4);
  token->invalidate("t1");
  expectEquals(token->get(), "t1", "Refused too early");
  advance(1);
  token->invalidate("t1");
  expectEquals(token->get(), "t2", "Refused token is renewed");
  // Already renewed by another thread
  advance(5);
  token->invalidate("t1");
  expectEquals(token->get(), "t2", "Previous token");
  // Server unavailable: the refused token is not used any more, attempts are spaced
  available = false;
  token->invalidate("t2");
  expectError<OAuth2Error>([&token]() { token->get(); }, "No token");
  expectError<OAuth2Error>([&token]() { token->get(); }, "Same error");
  anch::ut::assertThat(count == 3, "3 requests are expected, found {}", count);
  available = true;
  advance(5);
  expectEquals(token->get(), "t4", "Server is back");
  // Refused while its early renewal fails
  advance(75);
  available = false;
  during = [&token]() { token->invalidate("t4"); };
  expectError<OAuth2Error>([&token]() { token->get(); }, "Refused during its renewal");
}

void
testProviderThreads() {
  std::atomic<int> count = 0;
  std::atomic<int> running = 0;
  std::atomic<bool> available = false;
  const TokenClient client(factory([&](const Received&) {
    anch::ut::assertTrue(++running == 1, "One request at a time");
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    --running;
    ++count;
    return available ? json(R"({"access_token":"t","token_type":"Bearer","expires_in":300})") : json("", Status::BAD_GATEWAY);
  }), "https://idp.example.com/token", {.id = "app", .secret = "s"});
  const std::shared_ptr<anch::rest::RenewableToken> token = anch::rest::oauth2::clientCredentialsProvider(client, {.retryInterval = std::chrono::seconds(1)});
  const auto run = [&token](bool expected) {
    anch::ut::ThreadErrors errors;
    std::vector<std::thread> threads;
    for(int i = 0; i < 8; ++i) {
      threads.emplace_back(errors.wrap([&token, expected]() {
	for(int call = 0; call < 20; ++call) {
	  bool found = true;
	  try {
	    found = token->get() == "t";
	  } catch(const OAuth2Error&) {
	    found = false;
	  }
	  anch::ut::assertTrue(found == expected, "Unexpected result");
	}
      }));
    }
    for(std::thread& thread : threads) {
      thread.join();
    }
    errors.rethrow();
  };
  run(false);
  anch::ut::assertThat(count == 1, "The error is shared: {} requests", count.load());
  available = true;
  std::this_thread::sleep_for(std::chrono::milliseconds(1100));
  run(true);
  anch::ut::assertThat(count == 2, "The token is shared: {} requests", count.load());
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH REST OAuth 2.0 client tests")
    .description("Test provider metadata, token endpoint client and token provider")
    .add("urls", testUrls)
    .add("discover", testDiscover)
    .add("token-requests", testTokenRequests)
    .add("token-errors", testTokenErrors)
    .add("provider", testProvider)
    .add("provider-refused", testProviderRefused)
    .add("provider-threads", testProviderThreads);
}

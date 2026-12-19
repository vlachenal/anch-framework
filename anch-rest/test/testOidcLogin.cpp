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
// Login delegated to an OpenID Connect provider: example provider (examples/oidc), and answers made by the test
#include "oidc/apiTransport.hpp"
#include "oidc/oidcProvider.hpp"

#include <atomic>
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "crypto/b2t/base64url.hpp"
#include "crypto/bytes.hpp"
#include "crypto/keys.hpp"
#include "crypto/secretKey.hpp"
#include "jwt/jwk.hpp"
#include "jwt/signer.hpp"
#include "rest/client.hpp"
#include "rest/form.hpp"
#include "rest/formCodec.hpp"
#include "rest/oidc/login.hpp"
#include "rest/transport.hpp"

#include "ut/assert.hpp"
#include "ut/threadErrors.hpp"
#include "ut/unit.hpp"

using anch::rest::Client;
using anch::rest::Form;
using anch::rest::FormUrlEncoded;
using anch::rest::Request;
using anch::rest::Response;
using anch::rest::Status;
using anch::rest::oauth2::ClientFactory;
using anch::rest::oidc::Identity;
using anch::rest::oidc::LoginState;
using anch::rest::oidc::OidcError;
using anch::rest::oidc::OidcLogin;
using anch::rest::oidc::OidcLoginOptions;
using anch::rest::oidc::Reason;
using anch::rest::oidc::SealedStateStore;

/*! Custom claims of the ID tokens made by the test */
struct TestClaims {
  std::optional<std::string> nonce = std::nullopt;
  std::optional<std::string> azp = std::nullopt;
  std::optional<std::string> name = std::nullopt;
};

template<>
struct anch::Mapping<TestClaims> {
  static void
  registerObject(anch::ObjectMapper<TestClaims> auto& mapper) {
    mapper
      .registerField("nonce", &TestClaims::nonce)
      .registerField("azp", &TestClaims::azp)
      .registerField("name", &TestClaims::name);
  }
};

// Helpers +
namespace {

  const std::string ISSUER = "https://idp.example.com/oidc";
  const std::string CALLBACK = "https://app.example.com/auth/callback";

  std::chrono::system_clock::time_point currentTime = std::chrono::system_clock::now();

  /*! Transport which calls a function */
  class FunctionTransport: public anch::rest::Transport {
  private:
    std::function<Response(const std::string&, const Request&)> _server;

  public:
    explicit FunctionTransport(std::function<Response(const std::string&, const Request&)> server): _server(std::move(server)) {}

    virtual Response
    send(const std::string& url, const Request& request) override {
      return _server(url, request);
    }
  };

  /*! Browser: keeps the cookies of the application */
  class Browser {
  private:
    std::vector<std::pair<std::string, std::string>> _cookies;

  public:
    Request
    request(const std::string& target) const {
      Request request(anch::rest::Method::GET, target);
      std::string header;
      for(const auto& [name, value] : _cookies) {
	header += (header.empty() ? "" : "; ") + name + '=' + value;
      }
      if(!header.empty()) {
	request.getHeaders().set("Cookie", header);
      }
      return request;
    }

    void
    receive(const anch::rest::Headers& headers) {
      for(std::string_view header : headers.getAll("Set-Cookie")) {
	const std::string cookie(header);
	const std::string name = cookie.substr(0, cookie.find('='));
	std::erase_if(_cookies, [&name](const auto& entry) { return entry.first == name; });
	if(cookie.find("; Max-Age=0;") == std::string::npos) {
	  _cookies.emplace_back(name, cookie.substr(name.size() + 1, cookie.find(';') - name.size() - 1));
	}
      }
    }

    std::vector<std::pair<std::string, std::string>>&
    cookies() {
      return _cookies;
    }
  };

  /*! Query parameter of an URL */
  std::string
  parameter(const std::string& url, std::string_view name) {
    const Request request(anch::rest::Method::GET, url.substr(url.find('/', url.find("://") + 3)));
    return std::string(request.getQueryParameter(name).value_or(""));
  }

  std::string
  location(const Response& response) {
    return std::string(response.getHeaders().get("Location").value_or(""));
  }

  /*! Provider of which the answers are made by the test */
  struct FakeProvider {
    anch::crypto::PrivateKey<> key = anch::crypto::PrivateKey<>::generate(anch::crypto::KeyType::P256);
    anch::jwt::SigningKey signing = anch::jwt::SigningKey::asymmetric(anch::jwt::Algorithm::ES256, key, "k1");
    std::string jwks = anch::jwt::writeJwks({signing.verificationKey()});
    std::string metadata = R"({"issuer":"https://idp.example.com/oidc","token_endpoint":"https://idp.example.com/token",
      "authorization_endpoint":"https://idp.example.com/authorize?tenant=1","jwks_uri":"https://idp.example.com/jwks"})";
    std::atomic<bool> available = true;
    std::atomic<int> discoveries = 0;
    /*! Nonce of the last login */
    std::string nonce = {};
    /*! Answer of the token endpoint, the ID token below when it is empty */
    std::string tokens = {};
    Status tokenStatus = Status::OK;
    std::string tokenRequest = {};
    anch::jwt::Claims claims = {};
    TestClaims custom = {};
    std::optional<anch::jwt::SigningKey> signer = std::nullopt;

    FakeProvider() {
      reset();
    }

    void
    reset() {
      claims = anch::jwt::Claims();
      claims.issuer = ISSUER;
      claims.subject = "u-1";
      claims.audience = anch::jwt::Audience{{"app"}};
      claims.expiration = std::chrono::duration_cast<std::chrono::seconds>(currentTime.time_since_epoch()).count() + 300;
      custom = {.name = "Alice"};
      signer.reset();
      tokens.clear();
      tokenStatus = Status::OK;
    }

    Response
    handle(const std::string& url, const Request& request) {
      if(!available) {
	throw anch::rest::TransportError("Connection refused");
      }
      if(url == ISSUER + "/.well-known/openid-configuration") {
	++discoveries;
	return Response().contentType("application/json").body(metadata);
      }
      if(url == "https://idp.example.com/jwks") {
	return Response().contentType("application/json").body(jwks);
      }
      std::ostringstream body;
      body << request.getBody().rdbuf();
      tokenRequest = body.str();
      TestClaims all = custom;
      if(!all.nonce) {
	all.nonce = nonce;
      }
      return Response(tokenStatus).contentType("application/json")
	.body(!tokens.empty() ? tokens : R"({"access_token":"at-SENSITIVE","token_type":"Bearer","id_token":")"
	      + anch::jwt::Signer(signer.value_or(signing)).sign(claims, all) + "\"}");
    }

    ClientFactory
    factory() {
      return [this](const std::string& baseUrl) {
	return std::make_shared<Client>(std::make_unique<FunctionTransport>([this](const std::string& url, const Request& request) {
	  return handle(url, request);
	}), baseUrl);
      };
    }
  };

  std::shared_ptr<const SealedStateStore>
  sealedStore(std::string_view key = "0123456789abcdef0123456789abcdef") {
    return std::make_shared<const SealedStateStore>(anch::crypto::SecretKey(anch::crypto::asBytes(key)));
  }

  OidcLoginOptions
  options() {
    return {.issuer = ISSUER,
	    .client = {.id = "app", .secret = "s3cr3t-SENSITIVE"},
	    .redirectUri = CALLBACK,
	    .store = sealedStore(),
	    .scopes = "openid profile",
	    .clock = []() { return currentTime; }};
  }

  /*! Start a login, and return the request which finishes it */
  std::string
  start(const OidcLogin& login, Browser& browser, FakeProvider& provider, const std::string& returnTo = "/pets?page=2") {
    Request request = browser.request("/auth/login");
    request.addQueryParameter("returnTo", returnTo);
    const Response response = login.start(request);
    browser.receive(response.getHeaders());
    provider.nonce = parameter(location(response), "nonce");
    return "/auth/callback?code=code-SENSITIVE&state=" + parameter(location(response), "state");
  }

  /*! Check that a login is refused, and that its errors have no secret */
  void
  expectRefused(const std::function<void()>& call, Reason reason, std::string_view what, std::string_view detail = "") {
    try {
      call();
    } catch(const OidcError& error) {
      anch::ut::assertThat(error.getReason() == reason, "{}: unexpected reason {} ({})", what, static_cast<int>(error.getReason()),
			   error.getDetail());
      anch::ut::assertThat(error.getDetail().find(detail) != std::string::npos, "{}: unexpected detail '{}'", what, error.getDetail());
      const std::string text = error.what() + error.getDetail() + error.getCode();
      anch::ut::assertThat(text.find("SENSITIVE") == std::string::npos && text.find('\n') == std::string::npos, "{}: secret in '{}'",
			   what, text);
      return;
    }
    anch::ut::assertThat(false, "{}: an error is expected", what);
  }

}
// Helpers -

void
testStateStore() {
  const LoginState login{.state = "s", .nonce = "n", .codeVerifier = "v", .issuer = "i", .client = "c", .returnTo = "/a?b=\"é\"",
			 .expiration = 42};
  const std::string sealed = sealedStore()->save(login);
  anch::ut::assertTrue(sealed != sealedStore()->save(login), "Encryption has a random nonce");
  const std::optional<LoginState> found = sealedStore()->take(sealed); // another object with the same key
  anch::ut::assertTrue(found && found->state == "s" && found->nonce == "n" && found->codeVerifier == "v" && found->issuer == "i"
		       && found->client == "c" && found->returnTo == login.returnTo && found->expiration == 42, "Unexpected login");
  anch::ut::assertTrue(!sealedStore("another key of exactly 32 bytes.")->take(sealed), "Other key");
  for(std::size_t i = 0; i < sealed.size(); i += 7) {
    std::string modified = sealed;
    modified[i] = modified[i] == 'A' ? 'B' : 'A';
    anch::ut::assertThat(!sealedStore()->take(modified), "Modified character {}", i);
  }
  for(const std::string& value : {std::string(), std::string("a"), std::string("%"), sealed.substr(0, 20), sealed + "AAAA"}) {
    anch::ut::assertThat(!sealedStore()->take(value), "Invalid value '{}'", value);
  }
  for(const std::size_t size : {0U, 16U, 31U, 33U}) {
    bool refused = false;
    try {
      SealedStateStore store{anch::crypto::SecretKey(size)};
    } catch(const std::invalid_argument&) {
      refused = true;
    }
    anch::ut::assertThat(refused, "Key of {} bytes", size);
  }
}

void
testStart() {
  FakeProvider provider;
  OidcLoginOptions custom = options();
  custom.parameters = {{"ui_locales", "fr en"}};
  const OidcLogin login(provider.factory(), custom);
  anch::ut::assertTrue(provider.discoveries == 0, "The provider is not called by the constructor");
  const Response response = login.start(Request(anch::rest::Method::GET, "/auth/login"));
  const std::string url = location(response);
  anch::ut::assertTrue(response.getStatus() == Status::FOUND && response.getHeaders().get("Cache-Control") == "no-store", "Redirection");
  anch::ut::assertThat(url.starts_with("https://idp.example.com/authorize?tenant=1&response_type=code&client_id=app&"), "URL: {}", url);
  anch::ut::assertThat(parameter(url, "redirect_uri") == CALLBACK && parameter(url, "scope") == "openid profile"
		       && parameter(url, "code_challenge_method") == "S256" && parameter(url, "code_challenge").size() == 43
		       && parameter(url, "state").size() == 43 && parameter(url, "nonce").size() == 43
		       && parameter(url, "ui_locales") == "fr en", "Parameters: {}", url);
  const std::string cookie(response.getHeaders().get("Set-Cookie").value_or(""));
  anch::ut::assertThat(cookie.starts_with("__Host-oidc-login-" + parameter(url, "state").substr(0, 16) + '=')
		       && cookie.ends_with("; Path=/; Max-Age=600; Secure; HttpOnly; SameSite=Lax"), "Cookie: {}", cookie);
  const std::string other = location(login.start(Request(anch::rest::Method::GET, "/auth/login")));
  for(const std::string_view name : {"state", "nonce", "code_challenge"}) {
    anch::ut::assertThat(parameter(url, name) != parameter(other, name), "{} has to change", name);
  }
  anch::ut::assertTrue(provider.discoveries == 1, "Metadata are kept");
}

void
testReturnTo() {
  FakeProvider provider;
  const OidcLogin login(provider.factory(), options());
  for(const std::string returnTo : {"https://evil.example.com/", "//evil.example.com", "/\\evil.example.com", "\\\\evil.example.com",
				    "/\t/evil.example.com", "/a\r\nX: y", "evil.example.com", "javascript:alert(1)", "", " /a", "/é", "/a b"}) {
    Browser browser;
    expectRefused([&]() { start(login, browser, provider, returnTo); }, Reason::RETURN_TO, returnTo);
  }
  Browser browser;
  expectRefused([&]() { start(login, browser, provider, '/' + std::string(512, 'a')); }, Reason::RETURN_TO, "Too long");
  expectRefused([&]() { login.start(Request(anch::rest::Method::GET, "/l?returnTo=/a&returnTo=/b")); }, Reason::RETURN_TO, "Repeated");
  for(const std::string& returnTo : {std::string("/"), std::string("/pets?page=2&x=%2F#top"), '/' + std::string(511, 'a')}) {
    const std::string callback = start(login, browser, provider, returnTo);
    const Identity user = login.finish(browser.request(callback));
    anch::ut::assertThat(user.returnTo == returnTo, "Expected {}, found {}", returnTo, user.returnTo);
  }
  // Without parameter, and parameter disabled
  OidcLoginOptions fixed = options();
  fixed.returnToParameter = "";
  fixed.defaultReturnTo = "/home";
  const OidcLogin home(provider.factory(), fixed);
  const std::string callback = start(home, browser, provider, "https://evil.example.com/");
  anch::ut::assertTrue(home.finish(browser.request(callback)).returnTo == "/home", "Default return path");
}

void
testLogin() {
  // Example provider: login page included
  auto users = std::make_shared<oidc::MemoryUsers>();
  users->add("alice", "wonderland", {.subject = "u-1", .name = "Alice", .email = "alice@example.com", .roles = {"admin"}});
  auto clients = std::make_shared<oidc::MemoryClients>(std::vector<oidc::Client>{
      {.id = "app", .secret = "s3cr3t-SENSITIVE", .redirectUris = {CALLBACK}, .scopes = {"openid", "profile"}}});
  const std::unique_ptr<anch::rest::Api> idp = oidc::makeApi({.issuer = ISSUER, .clock = []() { return currentTime; }}, users, clients);
  const ClientFactory factory = [&idp](const std::string& baseUrl) {
    return std::make_shared<Client>(std::make_unique<ApiTransport>(*idp), baseUrl);
  };
  const OidcLogin login(factory, options());
  // Another process of the application finishes the login
  const OidcLogin process(factory, options());

  const auto authenticate = [&idp](const std::string& url) {
    Request page(anch::rest::Method::GET, url.substr(url.find('/', 8)));
    const Response form = idp->handle(page);
    anch::ut::assertThat(form.getStatus() == Status::OK, "Login page: {}", anch::rest::code(form.getStatus()));
    const std::string cookie(form.getHeaders().get("Set-Cookie").value_or(""));
    const std::string pair = cookie.substr(0, cookie.find(';'));
    Form fields;
    fields.add("csrf", pair.substr(pair.find('=') + 1)).add("login", std::string("alice")).add("password", std::string("wonderland"));
    for(const auto& [name, value] : page.getQueryParameters()) {
      fields.add(name, value);
    }
    std::ostringstream body;
    FormUrlEncoded::serialize(fields, body);
    Request post(anch::rest::Method::POST, "/oidc/authorize");
    post.getHeaders().set("Content-Type", "application/x-www-form-urlencoded");
    post.getHeaders().set("Cookie", pair);
    post.setBody(body.str());
    const std::string target = location(idp->handle(post));
    anch::ut::assertThat(target.starts_with(CALLBACK + '?'), "Redirection to the application: {}", target);
    return target.substr(target.find('/', 8));
  };

  Browser browser;
  Response started = login.start(browser.request("/auth/login?returnTo=/pets"));
  browser.receive(started.getHeaders());
  const Request callback = browser.request(authenticate(location(started)));
  const Identity user = process.finish(callback);
  anch::ut::assertTrue(user.subject == "u-1" && user.returnTo == "/pets" && !user.tokens.accessToken.empty(), "Unexpected user");
  anch::ut::assertThat(user.idToken.payload.find(R"("roles":["admin"])") != std::string::npos, "Payload: {}", user.idToken.payload);
  anch::ut::assertTrue(user.claims<TestClaims>().name == "Alice", "Claims of the application");
  Response response;
  process.clear(callback, response);
  browser.receive(response.getHeaders());
  anch::ut::assertTrue(browser.cookies().empty(), "The login cookie is removed");
  // Same request again: the browser has no cookie anymore, and the provider refuses the code of a copied cookie
  expectRefused([&]() { login.finish(browser.request("/auth/callback?code=x&state=" + std::string(callback.getQueryParameter("state").value()))); },
		Reason::STATE, "Cookie removed", "no cookie");
  expectRefused([&]() { login.finish(callback); }, Reason::TOKEN, "Code used twice", "invalid_grant");
  // The user is refused by the provider: error sent by redirection
  started = login.start(browser.request("/auth/login"));
  browser.receive(started.getHeaders());
  std::string url = location(started);
  url.replace(url.find("code_challenge_method=S256"), 26, "code_challenge_method=plai");
  Request invalid(anch::rest::Method::GET, url.substr(url.find('/', 8)));
  const std::string target = location(idp->handle(invalid));
  expectRefused([&]() { login.finish(browser.request(target.substr(target.find('/', 8)))); }, Reason::REFUSED, "Provider error", "invalid_request");
}

void
testStateRefused() {
  FakeProvider provider;
  const OidcLogin login(provider.factory(), options());
  Browser browser;
  const std::string callback = start(login, browser, provider);
  const auto refused = [&](const OidcLogin& target, const Request& request, std::string_view what, std::string_view detail) {
    provider.tokenRequest.clear();
    expectRefused([&]() { target.finish(request); }, Reason::STATE, what, detail);
    anch::ut::assertThat(provider.tokenRequest.empty(), "{}: the code must not be sent", what);
  };
  refused(login, Browser().request(callback), "Other browser", "no cookie");
  refused(login, browser.request("/auth/callback?code=c"), "No state", "state");
  refused(login, browser.request("/auth/callback?code=c&state="), "Empty state", "state");
  refused(login, browser.request(callback + "&state=x"), "Repeated state", "state");
  refused(login, browser.request("/auth/callback?code=c&state=" + std::string(42, 'a') + ';'), "Invalid state", "state");
  // Same cookie name, other state
  std::string other = callback;
  other.back() = other.back() == 'A' ? 'B' : 'A';
  refused(login, browser.request(other), "Other state", "another login");
  // Modified cookie
  Browser modified = browser;
  modified.cookies().front().second[30] = modified.cookies().front().second[30] == 'A' ? 'B' : 'A';
  refused(login, modified.request(callback), "Modified cookie", "modified");
  // Other key, other client, other issuer
  OidcLoginOptions changed = options();
  changed.store = sealedStore("another key of exactly 32 bytes.");
  refused(OidcLogin(provider.factory(), changed), browser.request(callback), "Other key", "modified");
  changed = options();
  changed.client.id = "other";
  refused(OidcLogin(provider.factory(), changed), browser.request(callback), "Other client", "another login");
  changed = options();
  changed.issuer = "https://other.example.com";
  refused(OidcLogin(provider.factory(), changed), browser.request(callback), "Other issuer", "another login");
  // Expiration, and the cookie is removed by the error
  currentTime += std::chrono::seconds(600);
  refused(login, browser.request(callback), "Expired login", "expired");
  anch::rest::Api api;
  api.get("/auth/callback", [&login](const Request& request) { return Response().body(login.finish(request).subject); });
  Request request = browser.request(callback);
  const Response response = api.handle(request);
  anch::ut::assertTrue(response.getStatus() == Status::BAD_REQUEST
		       && response.content() == "Unknown or expired login, please try again", "Answer of an error");
  browser.receive(response.getHeaders());
  anch::ut::assertTrue(browser.cookies().empty(), "The cookie is removed by an error");
}

void
testProviderErrors() {
  FakeProvider provider;
  provider.metadata.insert(1, "\"authorization_response_iss_parameter_supported\":true,");
  const OidcLogin login(provider.factory(), options());
  const std::string iss = "&iss=https%3A%2F%2Fidp.example.com%2Foidc";
  const auto refused = [&](const std::string& parameters, Reason reason, std::string_view what, std::string_view detail) {
    Browser browser;
    std::string callback = start(login, browser, provider);
    callback.replace(callback.find("code=code-SENSITIVE&"), 20, "");
    expectRefused([&]() { login.finish(browser.request(callback + parameters)); }, reason, what, detail);
  };
  refused("&error=access_denied&error_description=No%0Athanks" + iss, Reason::REFUSED, "Refused login", "access_denied: No thanks");
  refused("&error=%3Cscript%3E" + iss, Reason::REFUSED, "Invalid error code", "invalid_error");
  refused("&code=c&iss=https%3A%2F%2Fevil.example.com", Reason::RESPONSE, "Other issuer", "another issuer");
  refused("&error=access_denied&iss=https%3A%2F%2Fevil.example.com", Reason::RESPONSE, "Error of another issuer", "another issuer");
  refused("&code=c", Reason::RESPONSE, "No issuer", "without issuer");
  refused(iss, Reason::RESPONSE, "No code", "without code");
  refused("&code=" + iss, Reason::RESPONSE, "Empty code", "without code");
  refused("&code=a&code=b" + iss, Reason::RESPONSE, "Repeated code", "repeated");
  // Token endpoint
  provider.tokenStatus = Status::BAD_REQUEST;
  provider.tokens = R"({"error":"invalid_grant","error_description":"Code code-SENSITIVE is unknown"})";
  refused("&code=c" + iss, Reason::TOKEN, "Refused code", "invalid_grant");
  provider.tokens = "Bad gateway";
  provider.tokenStatus = Status::BAD_GATEWAY;
  refused("&code=c" + iss, Reason::UNAVAILABLE, "502", "502");
  provider.reset();
  provider.tokens = R"({"access_token":"at-SENSITIVE","token_type":"Bearer"})";
  refused("&code=c" + iss, Reason::TOKEN, "No ID token", "no ID token");
  provider.reset();
  Browser browser;
  const std::string callback = start(login, browser, provider) + iss;
  anch::ut::assertTrue(login.finish(browser.request(callback)).subject == "u-1", "Login");
  anch::ut::assertThat(provider.tokenRequest.find("redirect_uri=https%3A%2F%2Fapp.example.com%2Fauth%2Fcallback") != std::string::npos
		       && provider.tokenRequest.find("code_verifier=") != std::string::npos, "Token request: {}", provider.tokenRequest);
}

void
testIdTokenRefused() {
  FakeProvider provider;
  // A JWK set with a symmetric key: it is public
  const std::string secret(32, 's');
  provider.jwks.insert(provider.jwks.find('[') + 1, R"({"kty":"oct","alg":"HS256","kid":"h1","k":")"
		       + anch::crypto::Base64Url::encode(std::string_view(secret)) + "\"},");
  const OidcLogin login(provider.factory(), options());
  const auto finish = [&]() {
    Browser browser;
    const std::string callback = start(login, browser, provider);
    return login.finish(browser.request(callback));
  };
  const auto refused = [&](std::string_view what, std::string_view detail, const std::function<void()>& change) {
    provider.reset();
    change();
    expectRefused(finish, Reason::TOKEN, what, detail);
  };
  finish();
  refused("Other nonce", "nonce", [&]() { provider.custom.nonce = "other"; });
  refused("Empty nonce", "nonce", [&]() { provider.custom.nonce = ""; });
  refused("Other audience", "audience", [&]() { provider.claims.audience = anch::jwt::Audience{{"other"}}; });
  refused("No audience", "audience", [&]() { provider.claims.audience.reset(); });
  refused("Other issuer", "issuer", [&]() { provider.claims.issuer = "https://evil.example.com"; });
  refused("Several audiences without azp", "party", [&]() { provider.claims.audience = anch::jwt::Audience{{"app", "api"}}; });
  refused("Other azp", "party", [&]() { provider.custom.azp = "other"; });
  refused("No subject", "subject", [&]() { provider.claims.subject.reset(); });
  refused("No expiration", "expiration", [&]() { provider.claims.expiration.reset(); });
  refused("Expired", "Expired", [&]() { *provider.claims.expiration -= 360; });
  refused("Other key", "signature", [&]() {
    provider.signer = anch::jwt::SigningKey::asymmetric(anch::jwt::Algorithm::ES256,
							anch::crypto::PrivateKey<>::generate(anch::crypto::KeyType::P256), "k1");
  });
  refused("Symmetric key", "symmetric", [&]() {
    provider.signer = anch::jwt::SigningKey::hmac(anch::jwt::Algorithm::HS256,
						  std::make_shared<const anch::crypto::SecretKey>(anch::crypto::asBytes(secret)), "h1");
  });
  refused("Not a token", "ID token", [&]() {
    provider.tokens = R"({"access_token":"at-SENSITIVE","token_type":"Bearer","id_token":"SENSITIVE"})";
  });
  // Accepted: several audiences with azp, leeway
  provider.reset();
  provider.claims.audience = anch::jwt::Audience{{"app", "api"}};
  provider.custom.azp = "app";
  *provider.claims.expiration -= 359;
  anch::ut::assertTrue(finish().subject == "u-1", "Several audiences");
}

void
testUnavailable() {
  FakeProvider provider;
  provider.available = false;
  const OidcLogin login(provider.factory(), options()); // the application starts
  Browser browser;
  expectRefused([&]() { start(login, browser, provider); }, Reason::UNAVAILABLE, "Unavailable", "Connection refused");
  provider.available = true;
  expectRefused([&]() { start(login, browser, provider); }, Reason::UNAVAILABLE, "Attempts are spaced", "Connection refused");
  anch::ut::assertTrue(provider.discoveries == 0 && browser.cookies().empty(), "No attempt");
  currentTime += std::chrono::seconds(5);
  const std::string callback = start(login, browser, provider);
  provider.available = false;
  expectRefused([&]() { login.finish(browser.request(callback)); }, Reason::UNAVAILABLE, "Unavailable token endpoint", "Connection refused");
  // Incomplete metadata
  provider.available = true;
  provider.metadata = R"({"issuer":"https://idp.example.com/oidc","token_endpoint":"https://idp.example.com/token"})";
  expectRefused([&]() { start(OidcLogin(provider.factory(), options()), browser, provider); }, Reason::UNAVAILABLE, "No endpoint",
		"authorization endpoint");
  // Provider which does not answer: one thread waits for it, the others fail quickly
  std::atomic<bool> called = false;
  std::atomic<bool> released = false;
  FakeProvider slow;
  OidcLoginOptions impatient = options();
  impatient.discoveryWait = std::chrono::milliseconds(50);
  const OidcLogin blocked([&](const std::string& baseUrl) {
    return std::make_shared<Client>(std::make_unique<FunctionTransport>([&](const std::string& url, const Request& request) {
      called = true;
      while(!released) {
	std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
      return slow.handle(url, request);
    }), baseUrl);
  }, impatient);
  anch::ut::ThreadErrors failures;
  std::thread waiting(failures.wrap([&blocked]() {
    anch::ut::assertTrue(blocked.start(Request(anch::rest::Method::GET, "/l")).getStatus() == Status::FOUND, "The answer comes at last");
  }));
  while(!called) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  std::string unexpected;
  try {
    expectRefused([&]() { blocked.start(Request(anch::rest::Method::GET, "/l")); }, Reason::UNAVAILABLE, "Slow provider", "does not answer");
  } catch(const std::exception& error) {
    unexpected = error.what(); // the thread has to be joined
  }
  released = true;
  waiting.join();
  failures.rethrow();
  anch::ut::assertTrue(unexpected.empty(), unexpected);
  anch::ut::assertTrue(blocked.start(Request(anch::rest::Method::GET, "/l")).getStatus() == Status::FOUND && slow.discoveries == 1,
		       "Metadata are kept");
  // Several threads: one request
  FakeProvider shared;
  const OidcLogin threads(shared.factory(), options());
  anch::ut::ThreadErrors errors;
  std::vector<std::thread> running;
  for(int i = 0; i < 8; ++i) {
    running.emplace_back(errors.wrap([&threads]() {
      const Response response = threads.start(Request(anch::rest::Method::GET, "/auth/login"));
      anch::ut::assertTrue(response.getStatus() == Status::FOUND, "Redirection");
    }));
  }
  for(std::thread& thread : running) {
    thread.join();
  }
  errors.rethrow();
  anch::ut::assertThat(shared.discoveries == 1, "{} discoveries", shared.discoveries.load());
}

void
testConcurrentLogins() {
  FakeProvider provider;
  const OidcLogin login(provider.factory(), options());
  Browser browser;
  browser.cookies().emplace_back("theme", "dark");
  browser.cookies().emplace_back("__Host-oidc-login-x", "other");
  // Two tabs: the first login is finished after the second one
  const std::string first = start(login, browser, provider, "/first");
  const std::string nonce = provider.nonce;
  const std::string second = start(login, browser, provider, "/second");
  Request request = browser.request(second);
  anch::ut::assertTrue(login.finish(request).returnTo == "/second", "Second tab");
  Response response;
  login.clear(request, response);
  browser.receive(response.getHeaders());
  provider.nonce = nonce;
  anch::ut::assertTrue(login.finish(browser.request(first)).returnTo == "/first", "First tab");
  // Logins which are not finished do not fill the headers
  std::string last;
  for(int i = 0; i < 10; ++i) {
    last = start(login, browser, provider);
  }
  anch::ut::assertThat(browser.cookies().size() == 6, "2 other cookies and 4 logins are expected, found {}", browser.cookies().size());
  anch::ut::assertTrue(browser.cookies().front().first == "theme", "Other cookies are kept");
  anch::ut::assertTrue(login.finish(browser.request(last)).subject == "u-1", "The last login is kept");
  // Largest cookies: nginx refuses header lines of more than 8 KiB by default, other cookies need some place
  Browser full;
  for(int i = 0; i < 5; ++i) {
    start(login, full, provider, '/' + std::string(511, 'a'));
  }
  const std::size_t size = full.request("/").getHeaders().get("Cookie").value_or("").size();
  anch::ut::assertThat(full.cookies().size() == 4 && size > 4 * 512 && size < 5 * 1024, "Cookies of {} bytes", size);
}

void
testLoopback() {
  FakeProvider provider;
  OidcLoginOptions local = options();
  local.redirectUri = "http://localhost:8080/auth/callback";
  const OidcLogin login(provider.factory(), local);
  const Response response = login.start(Request(anch::rest::Method::GET, "/auth/login"));
  const std::string cookie(response.getHeaders().get("Set-Cookie").value_or(""));
  anch::ut::assertThat(cookie.starts_with("oidc-login-") && cookie.ends_with("; Path=/; Max-Age=600; HttpOnly; SameSite=Lax"),
		       "Cookie: {}", cookie);
  Browser browser;
  const std::string callback = start(login, browser, provider);
  anch::ut::assertTrue(login.finish(browser.request(callback)).subject == "u-1", "Login over http");
}

void
testConfiguration() {
  FakeProvider provider;
  const auto refused = [&provider](std::string_view what, const std::function<void(OidcLoginOptions&)>& change) {
    OidcLoginOptions changed = options();
    change(changed);
    try {
      OidcLogin login(provider.factory(), changed);
    } catch(const std::invalid_argument&) {
      return;
    }
    anch::ut::assertThat(false, "{} has to be refused", what);
  };
  refused("No issuer", [](OidcLoginOptions& opt) { opt.issuer = ""; });
  refused("http issuer", [](OidcLoginOptions& opt) { opt.issuer = "http://idp.example.com"; });
  refused("No client", [](OidcLoginOptions& opt) { opt.client.id = ""; });
  refused("No store", [](OidcLoginOptions& opt) { opt.store = nullptr; });
  refused("No openid", [](OidcLoginOptions& opt) { opt.scopes = "profile openid2"; });
  refused("No redirection URL", [](OidcLoginOptions& opt) { opt.redirectUri = ""; });
  refused("http redirection", [](OidcLoginOptions& opt) {
    opt.redirectUri = "http://app.example.com/callback";
    opt.policy.allowHttp = true;
  });
  refused("Reserved parameter", [](OidcLoginOptions& opt) { opt.parameters = {{"state", "x"}}; });
  refused("External default path", [](OidcLoginOptions& opt) { opt.defaultReturnTo = "//example.com"; });
  refused("Cookie name", [](OidcLoginOptions& opt) { opt.cookieName = "a b"; });
  refused("Lifetime", [](OidcLoginOptions& opt) { opt.lifetime = std::chrono::seconds(0); });
  const anch::rest::oauth2::ProviderMetadata metadata{.issuer = ISSUER, .tokenEndpoint = "https://idp.example.com/token",
						      .authorizationEndpoint = "https://idp.example.com/authorize",
						      .jwksUri = "https://idp.example.com/jwks"};
  refused("Metadata of another issuer", [&metadata](OidcLoginOptions& opt) {
    opt.issuer = "https://other.example.com";
    opt.metadata = metadata;
  });
  refused("Metadata without keys", [&metadata](OidcLoginOptions& opt) {
    opt.metadata = metadata;
    opt.metadata->jwksUri.reset();
  });
  // Provider without discovery
  OidcLoginOptions fixed = options();
  fixed.issuer = "";
  fixed.metadata = metadata;
  const OidcLogin login(provider.factory(), fixed);
  Browser browser;
  const std::string callback = start(login, browser, provider);
  anch::ut::assertTrue(login.finish(browser.request(callback)).subject == "u-1" && provider.discoveries == 0, "No discovery");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH REST OpenID Connect login tests")
    .description("Test delegated login with the example provider, and refused logins")
    .add("state-store", testStateStore)
    .add("start", testStart)
    .add("return-to", testReturnTo)
    .add("login", testLogin)
    .add("state-refused", testStateRefused)
    .add("provider-errors", testProviderErrors)
    .add("id-token-refused", testIdTokenRefused)
    .add("unavailable", testUnavailable)
    .add("concurrent-logins", testConcurrentLogins)
    .add("loopback", testLoopback)
    .add("configuration", testConfiguration);
}

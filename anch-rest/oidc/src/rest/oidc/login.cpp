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
#include "rest/oidc/login.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

#include "crypto/bytes.hpp"
#include "json/json.hpp"
#include "jwt/error.hpp"
#include "jwt/keySet.hpp"
#include "rest/headers.hpp"
#include "rest/jwks.hpp"
#include "rest/oauth2/error.hpp"
#include "rest/oauth2/pkce.hpp"
#include "rest/status.hpp"
#include "rest/transport.hpp"
#include "stringUtils.hpp"

using anch::jwt::JwtError;
using anch::jwt::Verified;
using anch::jwt::Verifier;
using anch::rest::Request;
using anch::rest::Response;
using anch::rest::SetCookie;
using anch::rest::oauth2::ClientFactory;
using anch::rest::oauth2::OAuth2Error;
using anch::rest::oauth2::ProviderMetadata;
using anch::rest::oauth2::TokenClient;
using anch::rest::oauth2::TokenResponse;
using anch::rest::oidc::Identity;
using anch::rest::oidc::LoginState;
using anch::rest::oidc::OidcError;
using anch::rest::oidc::OidcLogin;
using anch::rest::oidc::OidcLoginOptions;
using anch::rest::oidc::Reason;

namespace {

  /*! Maximum number of logins in progress in a browser: their cookies are sent with every request */
  constexpr std::size_t MAX_LOGINS = 4;

  /*! Size of a state: 256 bits in base64url */
  constexpr std::size_t STATE_SIZE = 43;

  /*! Number of characters of the state in the cookie name */
  constexpr std::size_t NAME_SIZE = 16;

  /*! Maximum size of the return path: it is in the cookies, and nginx accepts 8 KiB of them by default */
  constexpr std::size_t MAX_RETURN_TO = 512;

  /*! Maximum size of an ID token: some providers write many groups in it */
  constexpr std::size_t MAX_TOKEN = 64 * 1024;

  /*! Parameters of the authorization request set by the library */
  constexpr std::array<std::string_view, 9> RESERVED = {"response_type", "response_mode", "client_id", "redirect_uri", "scope",
							"state", "nonce", "code_challenge", "code_challenge_method"};

  /*!
   * \brief Claims of the ID token checked by the login
   */
  struct LoginClaims {
    /*! Nonce */
    std::optional<std::string> nonce = std::nullopt;
    /*! Authorized party */
    std::optional<std::string> authorizedParty = std::nullopt;
  };

}

template<>
struct anch::Mapping<LoginClaims> {
  static void
  registerObject(anch::ObjectMapper<LoginClaims> auto& mapper) {
    mapper
      .registerField("nonce", &LoginClaims::nonce)
      .registerField("azp", &LoginClaims::authorizedParty);
  }
};

namespace {

  /*!
   * Check that a text only has base64url characters
   *
   * \param text the text
   *
   * \return \c true when it is valid
   */
  bool
  isBase64Url(std::string_view text) noexcept {
    return std::all_of(text.begin(), text.end(), [](char c) {
      return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    });
  }

  /*!
   * Check a return path: path of this application, which can not be read as the URL of another site
   *
   * \param path the path
   *
   * \return \c true when it is valid
   */
  bool
  isLocalPath(std::string_view path) noexcept {
    // Browsers read a backslash as a slash, and ignore tabulations and line feeds
    return path.starts_with('/') && !path.starts_with("//") && path.size() <= MAX_RETURN_TO
      && std::all_of(path.begin(), path.end(), [](char c) { return c > 0x20 && c < 0x7f && c != '\\' && c != '"'; });
  }

  /*!
   * Check that a scope is requested
   *
   * \param scopes the scopes, separated by spaces
   * \param expected the scope
   *
   * \return \c true when it is requested
   */
  bool
  hasScope(const std::string& scopes, std::string_view expected) {
    std::istringstream input(scopes);
    for(std::string scope; input >> scope;) {
      if(scope == expected) {
	return true;
      }
    }
    return false;
  }

  /*!
   * Read a query parameter which can not be repeated (RFC 6749 section 3.1)
   *
   * \param request the request
   * \param name the parameter name
   * \param reason the reason of the error
   *
   * \return the value, empty when the parameter is not set
   */
  std::optional<std::string>
  parameter(const Request& request, std::string_view name, Reason reason = Reason::RESPONSE) {
    std::optional<std::string> res;
    for(const auto& [key, value] : request.getQueryParameters()) {
      if(key == name) {
	if(res) {
	  throw OidcError(reason, "repeated parameter " + std::string(name));
	}
	res = value;
      }
    }
    return res;
  }

  /*!
   * Error code of the provider, when it can be one (RFC 6749 section 4.1.2.1)
   *
   * \param code the code
   *
   * \return the code, \c invalid_error otherwise
   */
  std::string
  errorCode(const std::string& code) {
    const bool valid = !code.empty() && code.size() <= 64 && std::all_of(code.begin(), code.end(), [](char c) {
      return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
    });
    return valid ? code : "invalid_error";
  }

  /*!
   * Compare secrets in constant time
   *
   * \param left the first text
   * \param right the second text
   *
   * \return \c true when they are the same
   */
  bool
  sameSecret(std::string_view left, std::string_view right) noexcept {
    return anch::crypto::constantTimeEquals(anch::crypto::asBytes(left), anch::crypto::asBytes(right));
  }

}

struct OidcLogin::Provider {
  /*! Metadata */
  ProviderMetadata metadata;
  /*! ID tokens verifier */
  Verifier verifier;
};

OidcLogin::OidcLogin(ClientFactory factory, OidcLoginOptions options):
  _factory(std::move(factory)),
  _options(std::move(options)),
  _cookiePrefix(),
  _secure(_options.redirectUri.starts_with("https://")),
  _mutex(),
  _discovered(),
  _discovering(false),
  _provider(),
  _error(),
  _lastError() {
  if(!_factory || !_options.store) {
    throw std::invalid_argument("OpenID Connect login without clients factory or state store");
  }
  if(_options.client.id.empty()) {
    throw std::invalid_argument("OpenID Connect login without client identifier");
  }
  // Plain HTTP is accepted on the loopback interface only, whatever the rules on the URLs of the provider are
  static_cast<void>(anch::rest::oauth2::splitUrl(_options.redirectUri));
  if(!hasScope(_options.scopes, "openid")) {
    throw std::invalid_argument("OpenID Connect login without openid scope");
  }
  for(const auto& [name, value] : _options.parameters) {
    if(std::ranges::find(RESERVED, name) != RESERVED.end()) {
      throw std::invalid_argument("OpenID Connect login: parameter " + name + " is reserved");
    }
  }
  if(!isLocalPath(_options.defaultReturnTo)) {
    throw std::invalid_argument("OpenID Connect login: the default return path is not a path of the application");
  }
  const std::chrono::seconds zero(0);
  if(_options.lifetime <= zero || _options.leeway < zero || _options.retryInterval < zero || _options.discoveryWait < zero) {
    throw std::invalid_argument("Invalid OpenID Connect login durations");
  }
  _cookiePrefix = (_secure ? "__Host-" : "") + _options.cookieName + '-';
  static_cast<void>(cookie(std::string(STATE_SIZE, 'a'), "").format());
  if(_options.metadata) {
    if(_options.issuer.empty()) {
      _options.issuer = _options.metadata->issuer;
    }
    if(_options.issuer.empty() || _options.issuer != _options.metadata->issuer) {
      throw std::invalid_argument("OpenID Connect login: issuer of the metadata is expected");
    }
    _provider = makeProvider(*_options.metadata);
  } else {
    static_cast<void>(anch::rest::oauth2::splitUrl(_options.issuer, _options.policy));
  }
}

OidcLogin::~OidcLogin() {
  // Nothing to do
}

Response
OidcLogin::start(const Request& request) const {
  std::string returnTo = _options.defaultReturnTo;
  if(!_options.returnToParameter.empty()) {
    returnTo = parameter(request, _options.returnToParameter, Reason::RETURN_TO).value_or(returnTo);
  }
  if(!isLocalPath(returnTo)) {
    throw OidcError(Reason::RETURN_TO, "the return address is not a path of the application");
  }
  const std::shared_ptr<const Provider> current = provider();
  const std::chrono::seconds time = std::chrono::duration_cast<std::chrono::seconds>(now().time_since_epoch());
  const LoginState login{.state = anch::rest::oauth2::randomText(),
			 .nonce = anch::rest::oauth2::randomText(),
			 .codeVerifier = anch::rest::oauth2::randomText(),
			 .issuer = _options.issuer,
			 .client = _options.client.id,
			 .returnTo = std::move(returnTo),
			 .expiration = (time + _options.lifetime).count()};

  std::string location = *current->metadata.authorizationEndpoint;
  char separator = location.find('?') == std::string::npos ? '?' : '&';
  const auto add = [&location, &separator](std::string_view name, std::string_view value) {
    location += separator + anch::percentEncode(name) + '=' + anch::percentEncode(value);
    separator = '&';
  };
  add("response_type", "code");
  add("client_id", _options.client.id);
  add("redirect_uri", _options.redirectUri);
  add("scope", _options.scopes);
  add("state", login.state);
  add("nonce", login.nonce);
  add("code_challenge", anch::rest::oauth2::codeChallenge(login.codeVerifier));
  add("code_challenge_method", "S256");
  for(const auto& [name, value] : _options.parameters) {
    add(name, value);
  }

  Response response(anch::rest::Status::FOUND);
  response.header(anch::rest::header::LOCATION, location).header(anch::rest::header::CACHE_CONTROL, "no-store");
  // Logins in progress: browsers send the oldest cookies first
  std::vector<std::string_view> logins;
  for(const auto& [name, value] : request.getCookies()) {
    if(name.size() == _cookiePrefix.size() + NAME_SIZE && name.starts_with(_cookiePrefix)
       && isBase64Url(name.substr(_cookiePrefix.size()))) {
      logins.push_back(name.substr(_cookiePrefix.size()));
    }
  }
  for(std::size_t i = 0; i + MAX_LOGINS <= logins.size(); ++i) {
    response.cookie(cookie(logins[i], "").expired());
  }
  response.cookie(cookie(login.state, _options.store->save(login)));
  return response;
}

Identity
OidcLogin::finish(const Request& request) const {
  try {
    return authenticate(request);
  } catch(OidcError& error) {
    if(const std::optional<SetCookie> expired = expiredCookie(request)) {
      error.header(anch::rest::header::SET_COOKIE, expired->format());
    }
    throw;
  }
}

void
OidcLogin::clear(const Request& request, Response& response) const {
  if(const std::optional<SetCookie> expired = expiredCookie(request)) {
    response.cookie(*expired);
  }
}

std::chrono::system_clock::time_point
OidcLogin::now() const {
  return _options.clock ? _options.clock() : std::chrono::system_clock::now();
}

std::shared_ptr<const OidcLogin::Provider>
OidcLogin::provider() const {
  std::unique_lock lock(_mutex);
  // The other threads need the same answer: they wait for it, but not as long as the one which calls the provider
  if(!_provider && !_discovered.wait_for(lock, _options.discoveryWait, [this]() { return !_discovering; })) {
    throw OidcError(Reason::UNAVAILABLE, "the provider does not answer");
  }
  if(_provider) {
    return _provider;
  }
  const auto time = now();
  // The system clock can go back: the next attempt is then made at once
  if(_lastError && time >= *_lastError && time < *_lastError + _options.retryInterval) {
    throw OidcError(Reason::UNAVAILABLE, _error);
  }
  _discovering = true;
  lock.unlock();
  std::shared_ptr<const Provider> provider;
  std::string failure;
  try {
    provider = makeProvider(anch::rest::oauth2::discover(_factory, _options.issuer, _options.policy));
  } catch(const std::exception& error) {
    failure = error.what();
  } catch(...) {
    failure = "unknown error";
  }
  lock.lock();
  _discovering = false;
  _discovered.notify_all();
  if(!provider) {
    _error = failure;
    _lastError = now();
    throw OidcError(Reason::UNAVAILABLE, failure);
  }
  _provider = provider;
  return provider;
}

std::shared_ptr<const OidcLogin::Provider>
OidcLogin::makeProvider(ProviderMetadata metadata) const {
  if(!metadata.authorizationEndpoint || !metadata.jwksUri) {
    throw std::invalid_argument("OpenID Connect provider without authorization endpoint or keys");
  }
  static_cast<void>(anch::rest::oauth2::splitUrl(*metadata.authorizationEndpoint, _options.policy));
  static_cast<void>(anch::rest::oauth2::splitUrl(metadata.tokenEndpoint, _options.policy));
  const auto [base, path] = anch::rest::oauth2::splitUrl(*metadata.jwksUri, _options.policy);
  Verifier verifier(std::make_shared<const anch::jwt::RemoteKeySet>(anch::rest::jwksFetcher(_factory(base), path)),
		    {.issuer = metadata.issuer,
		     .audiences = {_options.client.id},
		     .leeway = _options.leeway,
		     .maxSize = MAX_TOKEN,
		     .clock = _options.clock});
  return std::make_shared<const Provider>(Provider{std::move(metadata), std::move(verifier)});
}

SetCookie
OidcLogin::cookie(std::string_view state, std::string value) const {
  // Lax: the browser comes back from another site
  return {.name = _cookiePrefix + std::string(state.substr(0, NAME_SIZE)),
	  .value = std::move(value),
	  .maxAge = _options.lifetime,
	  .secure = _secure,
	  .sameSite = anch::rest::SameSite::LAX};
}

std::optional<SetCookie>
OidcLogin::expiredCookie(const Request& request) const {
  const std::optional<std::string_view> state = request.getQueryParameter("state");
  if(!state || state->size() != STATE_SIZE || !isBase64Url(*state)) {
    return std::nullopt;
  }
  const SetCookie expired = cookie(*state, "").expired();
  return request.getCookie(expired.name) ? std::optional<SetCookie>(expired) : std::nullopt;
}

LoginState
OidcLogin::login(const Request& request) const {
  const std::optional<std::string> state = parameter(request, "state", Reason::STATE);
  if(!state || state->size() != STATE_SIZE || !isBase64Url(*state)) {
    throw OidcError(Reason::STATE, "missing or invalid state");
  }
  const std::optional<std::string_view> value = request.getCookie(cookie(*state, "").name);
  if(!value) {
    throw OidcError(Reason::STATE, "no cookie for this login");
  }
  std::optional<LoginState> login = _options.store->take(*value);
  if(!login) {
    throw OidcError(Reason::STATE, "unknown or modified login cookie");
  }
  if(!sameSecret(login->state, *state) || login->issuer != _options.issuer || login->client != _options.client.id) {
    throw OidcError(Reason::STATE, "cookie of another login");
  }
  if(std::chrono::duration_cast<std::chrono::seconds>(now().time_since_epoch()).count() >= login->expiration) {
    throw OidcError(Reason::STATE, "expired login");
  }
  return *std::move(login);
}

Identity
OidcLogin::authenticate(const Request& request) const {
  LoginState state = login(request);
  // RFC 9207: the answer is the one of this provider
  const std::optional<std::string> issuer = parameter(request, "iss");
  if(issuer && *issuer != _options.issuer) {
    throw OidcError(Reason::RESPONSE, "answer of another issuer");
  }
  if(const std::optional<std::string> error = parameter(request, "error")) {
    const std::string code = errorCode(*error);
    const std::string description = parameter(request, "error_description").value_or("").substr(0, 200);
    throw OidcError(Reason::REFUSED, code + (description.empty() ? "" : ": " + description), code);
  }
  const std::shared_ptr<const Provider> current = provider();
  if(!issuer && current->metadata.issuerParameter.value_or(false)) {
    throw OidcError(Reason::RESPONSE, "answer without issuer");
  }
  const std::optional<std::string> code = parameter(request, "code");
  if(!code || code->empty()) {
    throw OidcError(Reason::RESPONSE, "answer without code");
  }

  TokenResponse tokens;
  try {
    // One client by login: they do not wait for each other
    tokens = TokenClient(_factory, current->metadata.tokenEndpoint, _options.client, _options.policy)
      .exchange(*code, _options.redirectUri, state.codeVerifier);
  } catch(const OAuth2Error& error) {
    // The description is not reported: it can quote the code
    if(!error.getCode().empty()) {
      const std::string refusal = errorCode(error.getCode());
      throw OidcError(Reason::TOKEN, "code refused: " + refusal, refusal);
    }
    throw OidcError(Reason::UNAVAILABLE, error.what());
  } catch(const std::exception& error) {
    throw OidcError(Reason::UNAVAILABLE, std::string("token endpoint: ") + error.what());
  }
  if(!tokens.idToken) {
    throw OidcError(Reason::TOKEN, "no ID token");
  }
  Verified idToken = verify(*current, *tokens.idToken, state.nonce);
  std::string subject = *idToken.claims.subject;
  return Identity{.subject = std::move(subject),
		  .idToken = std::move(idToken),
		  .tokens = std::move(tokens),
		  .returnTo = std::move(state.returnTo)};
}

Verified
OidcLogin::verify(const Provider& provider, const std::string& token, const std::string& nonce) const {
  Verified verified;
  LoginClaims claims;
  try {
    verified = provider.verifier.check(token);
    std::istringstream input(verified.payload);
    claims = anch::json::deserialize<LoginClaims>(input, anch::jwt::detail::claimsOptions());
  } catch(const JwtError& error) {
    throw OidcError(error.getReason() == anch::jwt::Reason::KEY ? Reason::UNAVAILABLE : Reason::TOKEN,
		    std::string("ID token: ") + error.what());
  } catch(const anch::json::MappingError&) {
    throw OidcError(Reason::TOKEN, "ID token: invalid claims");
  }
  // Keys of a JWK set are public: a token signed with a symmetric one can be made by anybody
  if(verified.header.algorithm.starts_with("HS")) {
    throw OidcError(Reason::TOKEN, "ID token: symmetric signature");
  }
  if(!verified.claims.subject || verified.claims.subject->empty()) {
    throw OidcError(Reason::TOKEN, "ID token: no subject");
  }
  // OpenID Connect Core section 3.1.3.7: azp is needed with several audiences, and is this client
  if(claims.authorizedParty ? *claims.authorizedParty != _options.client.id : verified.claims.audience->values.size() > 1) {
    throw OidcError(Reason::TOKEN, "ID token: other authorized party");
  }
  if(!claims.nonce || !sameSecret(*claims.nonce, nonce)) {
    throw OidcError(Reason::TOKEN, "ID token: other nonce");
  }
  return verified;
}

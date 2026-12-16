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
#include "oidcProvider.hpp"

#include <algorithm>
#include <cstdint>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>

#include "codec/json.hpp"
#include "crypto/algorithms.hpp"
#include "crypto/b2t/base64.hpp"
#include "crypto/bytes.hpp"
#include "crypto/digest.hpp"
#include "json/json.hpp"
#include "jwt/jwk.hpp"
#include "jwt/signer.hpp"
#include "jwt/verifier.hpp"
#include "rest/form.hpp"
#include "rest/formCodec.hpp"
#include "rest/jwtAuthenticator.hpp"
#include "rest/oauth2/pkce.hpp"
#include "stringUtils.hpp"

using anch::rest::Form;
using anch::rest::FormUrlEncoded;
using anch::rest::Request;
using anch::rest::Response;
using anch::rest::Status;

// JSON documents +
namespace oidc {

  /*! Discovery document */
  struct Discovery {
    std::string issuer;
    std::string authorizationEndpoint;
    std::string tokenEndpoint;
    std::string userinfoEndpoint;
    std::string jwksUri;
    std::vector<std::string> scopes = {"openid", "profile", "email", "offline_access"};
    std::vector<std::string> responseTypes = {"code"};
    std::vector<std::string> grantTypes = {"authorization_code", "refresh_token", "client_credentials"};
    std::vector<std::string> subjectTypes = {"public"};
    std::vector<std::string> algorithms = {"ES256"};
    std::vector<std::string> authenticationMethods = {"client_secret_basic", "client_secret_post", "none"};
    std::vector<std::string> challengeMethods = {"S256"};
    bool issuerParameter = true;
  };

}

template<>
struct anch::Mapping<oidc::Discovery> {
  static void
  registerObject(anch::ObjectMapper<oidc::Discovery> auto& mapper) {
    mapper
      .registerField("issuer", &oidc::Discovery::issuer)
      .registerField("authorization_endpoint", &oidc::Discovery::authorizationEndpoint)
      .registerField("token_endpoint", &oidc::Discovery::tokenEndpoint)
      .registerField("userinfo_endpoint", &oidc::Discovery::userinfoEndpoint)
      .registerField("jwks_uri", &oidc::Discovery::jwksUri)
      .registerField("scopes_supported", &oidc::Discovery::scopes)
      .registerField("response_types_supported", &oidc::Discovery::responseTypes)
      .registerField("grant_types_supported", &oidc::Discovery::grantTypes)
      .registerField("subject_types_supported", &oidc::Discovery::subjectTypes)
      .registerField("id_token_signing_alg_values_supported", &oidc::Discovery::algorithms)
      .registerField("token_endpoint_auth_methods_supported", &oidc::Discovery::authenticationMethods)
      .registerField("code_challenge_methods_supported", &oidc::Discovery::challengeMethods)
      .registerField("authorization_response_iss_parameter_supported", &oidc::Discovery::issuerParameter);
  }
};

namespace oidc {

  /*! Token endpoint answer */
  struct Tokens {
    std::string accessToken;
    std::string tokenType = "Bearer";
    std::int64_t expiresIn = 0;
    std::string scope = {};
    std::optional<std::string> refreshToken = std::nullopt;
    std::optional<std::string> idToken = std::nullopt;
  };

}

template<>
struct anch::Mapping<oidc::Tokens> {
  static void
  registerObject(anch::ObjectMapper<oidc::Tokens> auto& mapper) {
    mapper
      .registerField("access_token", &oidc::Tokens::accessToken)
      .registerField("token_type", &oidc::Tokens::tokenType)
      .registerField("expires_in", &oidc::Tokens::expiresIn)
      .registerField("scope", &oidc::Tokens::scope)
      .registerField("refresh_token", &oidc::Tokens::refreshToken)
      .registerField("id_token", &oidc::Tokens::idToken);
  }
};

namespace oidc {

  /*! OAuth 2.0 error */
  struct Error {
    std::string error;
    std::string description;
  };

}

template<>
struct anch::Mapping<oidc::Error> {
  static void
  registerObject(anch::ObjectMapper<oidc::Error> auto& mapper) {
    mapper
      .registerField("error", &oidc::Error::error)
      .registerField("error_description", &oidc::Error::description);
  }
};

namespace oidc {

  /*! Claims of the user: ID token and user information */
  struct UserClaims {
    std::optional<std::string> subject = std::nullopt;
    std::optional<std::string> name = std::nullopt;
    std::optional<std::string> email = std::nullopt;
    std::optional<std::string> nonce = std::nullopt;
    std::vector<std::string> roles = {};
  };

}

template<>
struct anch::Mapping<oidc::UserClaims> {
  static void
  registerObject(anch::ObjectMapper<oidc::UserClaims> auto& mapper) {
    mapper
      .registerField("sub", &oidc::UserClaims::subject)
      .registerField("name", &oidc::UserClaims::name)
      .registerField("email", &oidc::UserClaims::email)
      .registerField("nonce", &oidc::UserClaims::nonce)
      .registerField("roles", &oidc::UserClaims::roles);
  }
};

namespace oidc {

  /*! Claims of the access tokens */
  struct AccessClaims {
    std::string clientId;
    std::string scope;
    std::vector<std::string> roles = {};
  };

}

template<>
struct anch::Mapping<oidc::AccessClaims> {
  static void
  registerObject(anch::ObjectMapper<oidc::AccessClaims> auto& mapper) {
    mapper
      .registerField("client_id", &oidc::AccessClaims::clientId)
      .registerField("scope", &oidc::AccessClaims::scope)
      .registerField("roles", &oidc::AccessClaims::roles);
  }
};
// JSON documents -

namespace {

  using oidc::Client;
  using oidc::Grant;
  using oidc::Tokens;
  using oidc::User;

  using Scopes = std::vector<std::string>;

  /*! Parameters of the authorization request, kept by the login form */
  const std::vector<std::string> AUTHORIZATION_PARAMETERS = {"response_type", "client_id", "redirect_uri", "scope", "state",
							     "nonce", "code_challenge", "code_challenge_method"};

  /*! Cookie of the login form (CSRF) */
  constexpr std::string_view CSRF_COOKIE = "oidc_csrf";

  /*! Authorization request refused: it is sent to the client by redirection */
  struct Refused {
    std::string error;
    std::string description;
  };

  /*! Token request refused */
  struct TokenError {
    std::string error;
    std::string description;
    Status status = Status::BAD_REQUEST;
  };

  // Helpers +
  bool
  sameText(std::string_view left, std::string_view right) {
    return anch::crypto::constantTimeEquals(anch::crypto::asBytes(left), anch::crypto::asBytes(right));
  }

  bool
  contains(const std::vector<std::string>& values, std::string_view value) {
    return std::find(values.begin(), values.end(), value) != values.end();
  }

  Scopes
  split(std::string_view text) {
    Scopes values;
    std::istringstream input{std::string(text)};
    for(std::string value; input >> value;) {
      if(!contains(values, value)) {
	values.push_back(value);
      }
    }
    return values;
  }

  std::string
  join(const Scopes& scopes) {
    std::string text;
    for(const std::string& scope : scopes) {
      text += (text.empty() ? "" : " ") + scope;
    }
    return text;
  }

  std::string
  escapeHtml(std::string_view text) {
    std::string res;
    for(const char c : text) {
      switch(c) {
      case '&': res += "&amp;"; break;
      case '<': res += "&lt;"; break;
      case '>': res += "&gt;"; break;
      case '"': res += "&quot;"; break;
      case '\'': res += "&#39;"; break;
      default: res += c;
      }
    }
    return res;
  }

  /*! Key of a code or refresh token in the store */
  std::string
  digest(std::string_view secret) {
    return anch::crypto::toHex(anch::crypto::Digest<anch::crypto::Sha256>::of(secret));
  }

  Response
  html(Status status, std::string_view title, std::string_view content) {
    // No form-action in the policy: browsers apply it to the redirection which follows the login
    return Response(status)
      .contentType("text/html; charset=utf-8")
      .header("Cache-Control", "no-store")
      .header("Content-Security-Policy", "default-src 'none'; style-src 'unsafe-inline'; base-uri 'none'; frame-ancestors 'none'")
      .header("X-Frame-Options", "DENY")
      .header("X-Content-Type-Options", "nosniff")
      .header("Referrer-Policy", "no-referrer")
      .body("<!DOCTYPE html>\n<html lang=\"en\"><head><meta charset=\"utf-8\">"
	    "<meta name=\"viewport\" content=\"width=device-width\"><title>" + escapeHtml(title) + "</title>"
	    "<style>body{font-family:sans-serif;max-width:22rem;margin:4rem auto;padding:0 1rem}"
	    "label{display:block;margin:1rem 0}input{width:100%;padding:.5rem;box-sizing:border-box}"
	    "button{padding:.5rem 1rem}.error{color:#b00020}</style></head><body><h1>" + escapeHtml(title) + "</h1>"
	    + std::string(content) + "</body></html>\n");
  }

  template<typename T>
  Response
  json(const T& value, Status status = Status::OK) {
    std::ostringstream out;
    anch::codec::Json::serialize(value, out, anch::codec::Side::SERVER);
    return Response(status).contentType("application/json").header("Cache-Control", "no-store").body(out.str());
  }

  /*! Read a parameter: a repeated parameter is refused (RFC 6749 section 3.1) */
  std::string
  parameter(const Form& form, std::string_view name) {
    const std::vector<std::string_view> values = form.fields(name);
    if(values.size() > 1) {
      throw Refused{"invalid_request", "repeated parameter"};
    }
    return values.empty() ? std::string() : std::string(values.front());
  }

  std::optional<std::string>
  cookie(const Request& request, std::string_view name) {
    for(const std::string& header : request.getHeaders().getAll(anch::rest::header::COOKIE)) {
      std::istringstream input(header);
      for(std::string pair; std::getline(input, pair, ';');) {
	const std::size_t start = pair.find_first_not_of(' ');
	const std::size_t equal = pair.find('=');
	if(start != std::string::npos && equal != std::string::npos && equal > start && pair.substr(start, equal - start) == name) {
	  return pair.substr(equal + 1);
	}
      }
    }
    return std::nullopt;
  }
  // Helpers -

  /*! Provider */
  class Provider {

    // Attributes +
  private:
    oidc::Options _options;
    std::shared_ptr<oidc::UserStore> _users;
    std::shared_ptr<oidc::ClientStore> _clients;
    std::shared_ptr<oidc::GrantStore> _grants;
    anch::jwt::Signer _signer;
    anch::jwt::VerificationKey _key;
    std::string _path;
    // Attributes -

    // Constructors +
  public:
    Provider(oidc::Options options, std::shared_ptr<oidc::UserStore> users, std::shared_ptr<oidc::ClientStore> clients,
	     std::shared_ptr<oidc::GrantStore> grants, const anch::jwt::SigningKey& key):
      _options(std::move(options)),
      _users(std::move(users)),
      _clients(std::move(clients)),
      _grants(std::move(grants)),
      _signer(key),
      _key(key.verificationKey()),
      _path() {
      const std::size_t scheme = _options.issuer.find("://");
      if(scheme == std::string::npos || _options.issuer.ends_with('/')) {
	throw std::invalid_argument("Issuer: an URL without trailing slash is expected");
      }
      const std::size_t path = _options.issuer.find('/', scheme + 3);
      _path = path == std::string::npos ? std::string() : _options.issuer.substr(path);
      if(_options.audience.empty()) {
	_options.audience = _options.issuer;
      }
    }
    // Constructors -

    // Methods +
  public:
    const std::string&
    path() const {
      return _path;
    }

    /*! Verifier of the access tokens. ID tokens are refused: their audience is the client. */
    anch::jwt::Verifier
    verifier() const {
      return anch::jwt::Verifier({_key}, {.issuer = _options.issuer, .audiences = {_options.audience}, .clock = _options.clock});
    }

    Response
    discovery() const {
      return json(oidc::Discovery{.issuer = _options.issuer,
				  .authorizationEndpoint = _options.issuer + "/authorize",
				  .tokenEndpoint = _options.issuer + "/token",
				  .userinfoEndpoint = _options.issuer + "/userinfo",
				  .jwksUri = _options.issuer + "/jwks"});
    }

    Response
    keys() const {
      return Response().contentType("application/json").header("Cache-Control", "max-age=300").body(anch::jwt::writeJwks({_key}));
    }

    /*! GET /authorize: login page */
    Response
    loginPage(const Request& request) const {
      Form form;
      for(const auto& [name, value] : request.getQueryParameters()) {
	form.add(name, value);
      }
      return authorize(form, [this](const Form& parameters, const Client&, const Scopes&) {
	return loginForm(parameters, {});
      });
    }

    /*! POST /authorize: checks the user, and redirects to the client with a code */
    Response
    login(const Request& request, const Form& form) const {
      // The form has to be the one of our page: cookie of the browser and hidden field are the same
      const std::optional<std::string> expected = cookie(request, CSRF_COOKIE);
      const std::optional<std::string_view> csrf = form.field("csrf");
      if(!expected || expected->empty() || !csrf || !sameText(*expected, *csrf)) {
	return html(Status::BAD_REQUEST, "Login expired", "<p>Go back to the application and try again.</p>");
      }
      // Parameters come from the browser: they are all checked again
      return authorize(form, [this](const Form& parameters, const Client& client, const Scopes& scopes) {
	const std::optional<User> user = _users->authenticate(parameters.field("login").value_or(""),
							      parameters.field("password").value_or(""));
	if(!user) {
	  return loginForm(parameters, "Invalid user or password");
	}
	const std::string code = anch::rest::oauth2::randomText();
	_grants->save(digest(code), Grant{.kind = Grant::Kind::CODE,
					  .client = client.id,
					  .subject = user->subject,
					  .scopes = scopes,
					  .expiration = now() + _options.codeLifetime,
					  .redirectUri = parameter(parameters, "redirect_uri"),
					  .codeChallenge = parameter(parameters, "code_challenge"),
					  .nonce = parameter(parameters, "nonce")});
	return redirect(parameters, {{"code", code}}).header("Set-Cookie", csrfCookie("", 0));
      });
    }

    /*! POST /token */
    Response
    token(const Request& request, const Form& form) const {
      try {
	const Client client = authenticate(request, form);
	const std::string type = parameter(form, "grant_type");
	if(type == "authorization_code") {
	  return json(exchange(client, form));
	}
	if(type == "refresh_token") {
	  return json(refresh(client, form));
	}
	if(type == "client_credentials") {
	  return json(service(client, form));
	}
	throw TokenError{"unsupported_grant_type", "unknown grant_type"};
      } catch(const TokenError& error) {
	Response response = json(oidc::Error{error.error, error.description}, error.status);
	if(error.status == Status::UNAUTHORIZED) {
	  response.header(anch::rest::header::WWW_AUTHENTICATE, "Basic realm=\"oidc\"");
	}
	return response;
      } catch(const Refused& error) {
	return json(oidc::Error{error.error, error.description}, Status::BAD_REQUEST);
      }
    }

    /*! GET /userinfo */
    Response
    userinfo() const {
      const std::optional<User> user = _users->find(anch::rest::SecurityContext::principal().name);
      if(!user) {
	return Response(Status::FORBIDDEN);
      }
      oidc::UserClaims claims = userClaims(*user, anch::rest::SecurityContext::principal().roles);
      claims.subject = user->subject;
      return json(claims);
    }

  private:
    std::chrono::system_clock::time_point
    now() const {
      return _options.clock ? _options.clock() : std::chrono::system_clock::now();
    }

    std::string
    csrfCookie(const std::string& value, int maxAge) const {
      return std::string(CSRF_COOKIE) + '=' + value + "; Path=" + _path + "/authorize; Max-Age=" + std::to_string(maxAge)
	+ "; HttpOnly; SameSite=Strict" + (_options.issuer.starts_with("https://") ? "; Secure" : "");
    }

    Response
    loginForm(const Form& parameters, std::string_view error) const {
      const std::string csrf = anch::rest::oauth2::randomText();
      std::string content;
      if(!error.empty()) {
	content += "<p class=\"error\">" + escapeHtml(error) + "</p>";
      }
      content += "<form method=\"post\" action=\"" + escapeHtml(_path) + "/authorize\">"
	"<input type=\"hidden\" name=\"csrf\" value=\"" + csrf + "\">";
      for(const std::string& name : AUTHORIZATION_PARAMETERS) {
	if(const std::optional<std::string_view> value = parameters.field(name)) {
	  content += "<input type=\"hidden\" name=\"" + name + "\" value=\"" + escapeHtml(*value) + "\">";
	}
      }
      content += "<label>User <input name=\"login\" autocomplete=\"username\" required autofocus></label>"
	"<label>Password <input name=\"password\" type=\"password\" autocomplete=\"current-password\" required></label>"
	"<button>Log in</button></form>";
      return html(error.empty() ? Status::OK : Status::UNAUTHORIZED, "Log in", content)
	.header("Set-Cookie", csrfCookie(csrf, 600));
    }

    /*! Redirect to the client: its redirection URI has been checked */
    Response
    redirect(const Form& form, const std::vector<std::pair<std::string, std::string>>& result) const {
      std::string location = parameter(form, "redirect_uri");
      char separator = location.find('?') == std::string::npos ? '?' : '&';
      const auto add = [&location, &separator](std::string_view name, std::string_view value) {
	location += separator + std::string(name) + '=' + anch::percentEncode(value);
	separator = '&';
      };
      for(const auto& [name, value] : result) {
	add(name, value);
      }
      if(const std::optional<std::string_view> state = form.field("state")) {
	add("state", *state);
      }
      add("iss", _options.issuer); // RFC 9207: the client checks which provider answers
      return Response(Status::SEE_OTHER)
	.header("Location", location)
	.header("Cache-Control", "no-store")
	.header("Referrer-Policy", "no-referrer");
    }

    /*! Check an authorization request, then call the next step */
    Response
    authorize(const Form& form, const std::function<Response(const Form&, const Client&, const Scopes&)>& next) const {
      // Unknown client or redirection URI: never redirect, the target can be an attacker
      const std::vector<std::string_view> ids = form.fields("client_id");
      const std::vector<std::string_view> uris = form.fields("redirect_uri");
      const std::optional<Client> client = ids.size() == 1 ? _clients->find(ids.front()) : std::nullopt;
      if(!client || uris.size() != 1 || !contains(client->redirectUris, uris.front())) {
	return html(Status::BAD_REQUEST, "Invalid request", "<p>Unknown application or redirection address.</p>");
      }
      try {
	for(const std::string& name : AUTHORIZATION_PARAMETERS) {
	  static_cast<void>(parameter(form, name));
	}
	if(parameter(form, "response_type") != "code") {
	  throw Refused{"unsupported_response_type", "code is expected"};
	}
	// Base64url of a SHA-256 digest: 43 characters
	if(parameter(form, "code_challenge_method") != "S256" || parameter(form, "code_challenge").size() != 43) {
	  throw Refused{"invalid_request", "PKCE with S256 is required"};
	}
	const Scopes scopes = split(parameter(form, "scope"));
	if(!contains(scopes, "openid") || !allowed(*client, scopes)) {
	  throw Refused{"invalid_scope", "openid and scopes of the client are expected"};
	}
	return next(form, *client, scopes);
      } catch(const Refused& refused) {
	if(form.fields("state").size() > 1) { // state can not be sent back
	  return html(Status::BAD_REQUEST, "Invalid request", "<p>Repeated parameter.</p>");
	}
	return redirect(form, {{"error", refused.error}, {"error_description", refused.description}});
      }
    }

    static bool
    allowed(const Client& client, const Scopes& scopes) {
      return std::all_of(scopes.begin(), scopes.end(), [&client](const std::string& scope) {
	return contains(client.scopes, scope);
      });
    }

    /*! Authenticate the client of a token request */
    Client
    authenticate(const Request& request, const Form& form) const {
      std::string id = parameter(form, "client_id");
      std::string secret = parameter(form, "client_secret");
      const std::vector<std::string>& headers = request.getHeaders().getAll(anch::rest::header::AUTHORIZATION);
      if(!headers.empty()) {
	if(headers.size() > 1 || !headers.front().starts_with("Basic ") || !secret.empty()) {
	  throw TokenError{"invalid_request", "one client authentication is expected"};
	}
	// Form encoded identifier and secret: read as the form "identifier=secret"
	Form credentials;
	try {
	  std::string text = anch::crypto::Base64::decode(headers.front().substr(6));
	  const std::size_t colon = text.find(':');
	  if(colon == std::string::npos) {
	    throw std::invalid_argument("Basic");
	  }
	  text[colon] = '=';
	  std::istringstream input(text);
	  FormUrlEncoded::deserialize(credentials, input, anch::codec::MediaType("application", "x-www-form-urlencoded"),
				      anch::codec::Side::SERVER);
	} catch(const std::exception&) {
	  throw TokenError{"invalid_client", "invalid credentials", Status::UNAUTHORIZED};
	}
	if(credentials.size() != 1 || (!id.empty() && id != credentials.getParts().front().getName())) {
	  throw TokenError{"invalid_client", "invalid credentials", Status::UNAUTHORIZED};
	}
	id = credentials.getParts().front().getName();
	secret = std::string(credentials.field(id).value_or(""));
      }
      const std::optional<Client> client = _clients->find(id);
      // A public client has no secret: its codes are protected by PKCE
      if(!client || !sameText(client->secret, secret)) {
	throw TokenError{"invalid_client", "invalid credentials", Status::UNAUTHORIZED};
      }
      return *client;
    }

    /*! Take a code or a refresh token: it is used once, even when the request is refused */
    Grant
    take(Grant::Kind kind, const std::string& secret, const Client& client) const {
      const std::optional<Grant> grant = _grants->take(digest(secret));
      if(!grant || grant->kind != kind || grant->client != client.id || grant->expiration <= now()) {
	throw TokenError{"invalid_grant", "invalid, expired or already used"};
      }
      return *grant;
    }

    Tokens
    exchange(const Client& client, const Form& form) const {
      const Grant grant = take(Grant::Kind::CODE, parameter(form, "code"), client);
      if(grant.redirectUri != parameter(form, "redirect_uri")
	 || !sameText(grant.codeChallenge, anch::rest::oauth2::codeChallenge(parameter(form, "code_verifier")))) {
	throw TokenError{"invalid_grant", "invalid redirect_uri or code_verifier"};
      }
      return userTokens(client, grant);
    }

    Tokens
    refresh(const Client& client, const Form& form) const {
      return userTokens(client, take(Grant::Kind::REFRESH_TOKEN, parameter(form, "refresh_token"), client));
    }

    Tokens
    service(const Client& client, const Form& form) const {
      if(!client.service || client.secret.empty()) {
	throw TokenError{"unauthorized_client", "client_credentials is not allowed"};
      }
      const Scopes scopes = split(parameter(form, "scope"));
      // There is no user: scopes of the users are refused
      if(!allowed(client, scopes) || contains(scopes, "openid") || contains(scopes, "offline_access")) {
	throw TokenError{"invalid_scope", "scopes are not allowed"};
      }
      return accessToken(client, client.id, scopes, {});
    }

    Tokens
    userTokens(const Client& client, const Grant& grant) const {
      const std::optional<User> user = _users->find(grant.subject);
      if(!user) {
	throw TokenError{"invalid_grant", "unknown user"};
      }
      Tokens tokens = accessToken(client, user->subject, grant.scopes, user->roles);
      oidc::UserClaims claims = userClaims(*user, std::set<std::string, std::less<>>(grant.scopes.begin(), grant.scopes.end()));
      if(!grant.nonce.empty()) {
	claims.nonce = grant.nonce;
      }
      tokens.idToken = _signer.sign(registeredClaims(user->subject, client.id), claims);
      if(contains(grant.scopes, "offline_access")) {
	const std::string token = anch::rest::oauth2::randomText();
	_grants->save(digest(token), Grant{.kind = Grant::Kind::REFRESH_TOKEN,
					   .client = client.id,
					   .subject = user->subject,
					   .scopes = grant.scopes,
					   .expiration = now() + _options.refreshLifetime});
	tokens.refreshToken = token;
      }
      return tokens;
    }

    Tokens
    accessToken(const Client& client, const std::string& subject, const Scopes& scopes, std::vector<std::string> roles) const {
      Tokens tokens;
      tokens.scope = join(scopes);
      tokens.expiresIn = _options.tokenLifetime.count();
      tokens.accessToken = _signer.sign(registeredClaims(subject, _options.audience),
					oidc::AccessClaims{.clientId = client.id, .scope = tokens.scope, .roles = std::move(roles)});
      return tokens;
    }

    anch::jwt::Claims
    registeredClaims(const std::string& subject, const std::string& audience) const {
      const std::int64_t time = std::chrono::duration_cast<std::chrono::seconds>(now().time_since_epoch()).count();
      anch::jwt::Claims claims;
      claims.issuer = _options.issuer;
      claims.subject = subject;
      claims.audience = anch::jwt::Audience{{audience}};
      claims.issuedAt = time;
      claims.expiration = time + _options.tokenLifetime.count();
      claims.id = anch::rest::oauth2::randomText();
      return claims;
    }

    static oidc::UserClaims
    userClaims(const User& user, const std::set<std::string, std::less<>>& scopes) {
      oidc::UserClaims claims;
      claims.roles = user.roles;
      if(scopes.contains("profile")) {
	claims.name = user.name;
      }
      if(scopes.contains("email")) {
	claims.email = user.email;
      }
      return claims;
    }
    // Methods -

  };

}

namespace oidc {

  // Memory stores +
  void
  MemoryUsers::add(const std::string& login, const std::string& password, User user) {
    _accounts.insert_or_assign(login, Account{std::move(user), password});
  }

  std::optional<User>
  MemoryUsers::authenticate(std::string_view login, std::string_view password) {
    const auto account = _accounts.find(login);
    if(account == _accounts.end() || !sameText(account->second.password, password)) {
      return std::nullopt;
    }
    return account->second.user;
  }

  std::optional<User>
  MemoryUsers::find(std::string_view subject) {
    for(const auto& [login, account] : _accounts) {
      if(account.user.subject == subject) {
	return account.user;
      }
    }
    return std::nullopt;
  }

  MemoryClients::MemoryClients(std::vector<Client> clients):
    _clients(std::move(clients)) {
    // Nothing to do
  }

  std::optional<Client>
  MemoryClients::find(std::string_view id) {
    for(const Client& client : _clients) {
      if(client.id == id) {
	return client;
      }
    }
    return std::nullopt;
  }

  MemoryGrants::MemoryGrants(std::function<std::chrono::system_clock::time_point()> clock):
    _clock(std::move(clock)),
    _mutex(),
    _grants() {
    // Nothing to do
  }

  void
  MemoryGrants::save(const std::string& key, const Grant& grant) {
    std::lock_guard lock(_mutex);
    const auto time = _clock ? _clock() : std::chrono::system_clock::now();
    std::erase_if(_grants, [&time](const auto& entry) { return entry.second.expiration <= time; });
    _grants.insert_or_assign(key, grant);
  }

  std::optional<Grant>
  MemoryGrants::take(const std::string& key) {
    std::lock_guard lock(_mutex);
    auto node = _grants.extract(key);
    if(node.empty()) {
      return std::nullopt;
    }
    return std::move(node.mapped());
  }
  // Memory stores -

  std::unique_ptr<anch::rest::Api>
  makeApi(Options options, std::shared_ptr<UserStore> users, std::shared_ptr<ClientStore> clients,
	  std::shared_ptr<GrantStore> grants) {
    if(!grants) {
      grants = std::make_shared<MemoryGrants>(options.clock);
    }
    const anch::crypto::PrivateKey<> key = options.key ? *options.key
      : anch::crypto::PrivateKey<>::generate(anch::crypto::KeyType::P256);
    const auto provider = std::make_shared<const Provider>(std::move(options), std::move(users), std::move(clients), std::move(grants),
      anch::jwt::SigningKey::asymmetric(anch::jwt::Algorithm::ES256, key, anch::rest::oauth2::randomText().substr(0, 8)));
    const std::string& path = provider->path();
    auto api = std::make_unique<anch::rest::Api>();
    // Only /userinfo has access tokens ; the Basic credentials of /token are those of a client, read by the endpoint
    api->security({.authenticators = {std::make_shared<const anch::rest::JwtAuthenticator>(provider->verifier(),
	  anch::rest::JwtAuthenticatorOptions{.realm = "oidc", .rolesClaim = "scope"})}});
    api->get(path + "/.well-known/openid-configuration", [provider]() { return provider->discovery(); }).anonymous();
    api->get(path + "/jwks", [provider]() { return provider->keys(); }).anonymous();
    api->get(path + "/authorize", [provider](const Request& request) { return provider->loginPage(request); }).anonymous();
    api->post(path + "/authorize", [provider](const Request& request, anch::rest::Body<Form> form) {
      return provider->login(request, *form);
    }).consumes<FormUrlEncoded>().anonymous();
    api->post(path + "/token", [provider](const Request& request, anch::rest::Body<Form> form) {
      return provider->token(request, *form);
    }).consumes<FormUrlEncoded>().anonymous();
    api->get(path + "/userinfo", [provider]() { return provider->userinfo(); }).roles({"openid"});
    api->validate();
    return api;
  }

}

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
#include "rest/security.hpp"

#include <algorithm>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

#include "crypto/bytes.hpp"

#include "rest/httpException.hpp"

using anch::rest::ApiKeyAuthenticator;
using anch::rest::ApiKeyCheck;
using anch::rest::ApiKeyLocation;
using anch::rest::Authenticator;
using anch::rest::BasicAuthenticator;
using anch::rest::BasicCheck;
using anch::rest::BearerAuthenticator;
using anch::rest::BearerCheck;
using anch::rest::HttpException;
using anch::rest::Principal;
using anch::rest::Request;
using anch::rest::Status;

namespace {

  /*!
   * Quote a realm (quoted-string of RFC 9110)
   *
   * \param realm the realm
   *
   * \return the quoted realm
   *
   * \throw std::invalid_argument control characters
   */
  std::string
  quoteRealm(std::string_view realm) {
    std::string quoted("\"");
    for(char c : realm) {
      const auto byte = static_cast<unsigned char>(c);
      if(byte < 0x20 || byte == 0x7f) {
	throw std::invalid_argument("Invalid realm: control character");
      }
      if(c == '"' || c == '\\') {
	quoted.push_back('\\');
      }
      quoted.push_back(c);
    }
    quoted.push_back('"');
    return quoted;
  }

  /*!
   * Compare strings case insensitively (ASCII)
   *
   * \param left the first string
   * \param right the second string
   *
   * \return \c true when they are equal
   */
  bool
  equalsIgnoreCase(std::string_view left, std::string_view right) noexcept {
    return std::ranges::equal(left, right, [](char l, char r) {
      auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
      return lower(l) == lower(r);
    });
  }

  /*!
   * Check if a string is a token (RFC 9110 tchar)
   *
   * \param value the string
   *
   * \return \c true when it is a non empty token
   */
  bool
  isToken(std::string_view value) noexcept {
    static constexpr std::string_view SPECIALS = "!#$%&'*+-.^_`|~";
    return !value.empty() && std::all_of(value.begin(), value.end(), [](char c) {
      return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')
	|| SPECIALS.find(c) != std::string_view::npos;
    });
  }

  /*!
   * Trim spaces and tabulations
   *
   * \param value the string
   *
   * \return the trimmed string
   */
  std::string_view
  trim(std::string_view value) noexcept {
    const std::size_t start = value.find_first_not_of(" \t");
    if(start == std::string_view::npos) {
      return {};
    }
    return value.substr(start, value.find_last_not_of(" \t") - start + 1);
  }

  /*!
   * Value of a base64 character (standard alphabet)
   *
   * \param c the character
   *
   * \return the value, -1 when \c c is not in the alphabet
   */
  int
  base64Value(char c) noexcept {
    if(c >= 'A' && c <= 'Z') {
      return c - 'A';
    }
    if(c >= 'a' && c <= 'z') {
      return c - 'a' + 26;
    }
    if(c >= '0' && c <= '9') {
      return c - '0' + 52;
    }
    if(c == '+') {
      return 62;
    }
    if(c == '/') {
      return 63;
    }
    return -1;
  }

  /*!
   * Decode base64 credentials (standard alphabet, padded)
   *
   * \param text the base64 text
   * \param decoded the decoded bytes (reserved once: no copy of the credentials is left in memory)
   *
   * \return \c false for invalid base64
   */
  bool
  decodeBase64(std::string_view text, std::string& decoded) {
    if(text.empty() || text.size() % 4 != 0) {
      return false;
    }
    std::size_t padding = 0;
    while(padding < 2 && text[text.size() - 1 - padding] == '=') {
      ++padding;
    }
    decoded.reserve(text.size() / 4 * 3);
    std::uint32_t buffer = 0;
    unsigned bits = 0;
    for(std::size_t i = 0 ; i < text.size() - padding ; ++i) {
      const int value = base64Value(text[i]);
      if(value < 0) {
	return false;
      }
      buffer = (buffer << 6) | static_cast<std::uint32_t>(value);
      bits += 6;
      if(bits >= 8) {
	bits -= 8;
	decoded.push_back(static_cast<char>((buffer >> bits) & 0xff));
      }
    }
    // Unused bits are 0 (one text per value)
    return (buffer & ((1u << bits) - 1)) == 0;
  }

  /*!
   * Erase a string content
   *
   * \param value the string
   */
  void
  erase(std::string& value) noexcept {
    value.resize(value.capacity()); // whole buffer, without reallocation
    anch::crypto::secureErase(std::as_writable_bytes(std::span(value.data(), value.size())));
    value.clear();
  }

  /*!
   * Check if a character belongs to RFC 6750 b64token
   *
   * \param c the character
   *
   * \return \c true when it does
   */
  bool
  isTokenChar(char c) noexcept {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')
      || c == '-' || c == '.' || c == '_' || c == '~' || c == '+' || c == '/';
  }

}

// Authenticator +
Authenticator::~Authenticator() {
  // Nothing to do
}

std::optional<std::string>
Authenticator::credentials(const Request& request) const {
  const std::vector<std::string>& values = request.getHeaders().getAll(anch::rest::header::AUTHORIZATION);
  if(values.empty()) {
    return std::nullopt;
  }
  if(values.size() > 1) {
    throw HttpException(Status::BAD_REQUEST);
  }
  // credentials = auth-scheme [ 1*SP token68 ]
  const std::string_view value = values.front();
  const std::size_t space = value.find(' ');
  if(!equalsIgnoreCase(value.substr(0, space), scheme())) {
    return std::nullopt;
  }
  if(space == std::string_view::npos) {
    return std::string();
  }
  std::string_view credentials = value.substr(space);
  credentials.remove_prefix(std::min(credentials.find_first_not_of(' '), credentials.size()));
  return std::string(credentials);
}

std::string
Authenticator::rejection() const {
  return challenge();
}
// Authenticator -

// Basic +
BasicAuthenticator::BasicAuthenticator(std::string_view realm, BasicCheck check):
  _challenge("Basic realm=" + quoteRealm(realm) + ", charset=\"UTF-8\""),
  _check(std::move(check)) {
  if(!_check) {
    throw std::invalid_argument("Basic authentication: no credentials check");
  }
}

std::string_view
BasicAuthenticator::scheme() const noexcept {
  return "Basic";
}

std::optional<Principal>
BasicAuthenticator::authenticate(std::string_view credentials) const {
  std::string decoded;
  struct Eraser {
    std::string& value;
    ~Eraser() {
      erase(value);
    }
  } eraser{decoded};
  if(!decodeBase64(credentials, decoded)) {
    return std::nullopt;
  }
  const std::size_t colon = decoded.find(':');
  if(colon == std::string::npos || colon == 0) {
    return std::nullopt;
  }
  const std::string_view view(decoded);
  std::optional<Principal> principal = _check(view.substr(0, colon), view.substr(colon + 1));
  if(principal) {
    principal->scheme = scheme();
  }
  return principal;
}

std::string
BasicAuthenticator::challenge() const {
  return _challenge;
}
// Basic -

// Bearer +
BearerAuthenticator::BearerAuthenticator(std::string_view realm, BearerCheck check):
  _realm("realm=" + quoteRealm(realm)),
  _check(std::move(check)) {
  if(!_check) {
    throw std::invalid_argument("Bearer authentication: no token check");
  }
}

std::string_view
BearerAuthenticator::scheme() const noexcept {
  return "Bearer";
}

std::optional<Principal>
BearerAuthenticator::authenticate(std::string_view credentials) const {
  // b64token = 1*( ALPHA / DIGIT / "-" / "." / "_" / "~" / "+" / "/" ) *"="
  const std::size_t end = credentials.find_last_not_of('=');
  if(end == std::string_view::npos
     || !std::all_of(credentials.begin(), credentials.begin() + static_cast<std::ptrdiff_t>(end + 1), isTokenChar)) {
    return std::nullopt;
  }
  std::optional<Principal> principal = _check(credentials);
  if(principal) {
    principal->scheme = scheme();
    principal->token = std::string(credentials);
  }
  return principal;
}

std::string
BearerAuthenticator::challenge() const {
  return "Bearer " + _realm;
}

std::string
BearerAuthenticator::rejection() const {
  return "Bearer " + _realm + ", error=\"invalid_token\"";
}
// Bearer -

// API key +
ApiKeyAuthenticator::ApiKeyAuthenticator(std::string_view scheme, std::string_view name, ApiKeyLocation location,
					 ApiKeyCheck check):
  _scheme(scheme),
  _name(name),
  _location(location),
  _check(std::move(check)) {
  if(!isToken(_scheme) || !isToken(_name)) {
    throw std::invalid_argument("API key authentication: invalid scheme or name");
  }
  if(!_check) {
    throw std::invalid_argument("API key authentication: no key check");
  }
}

std::string_view
ApiKeyAuthenticator::scheme() const noexcept {
  return _scheme;
}

std::optional<std::string>
ApiKeyAuthenticator::credentials(const Request& request) const {
  switch(_location) {
  case ApiKeyLocation::HEADER: {
    const std::vector<std::string>& values = request.getHeaders().getAll(_name);
    if(values.empty()) {
      return std::nullopt;
    }
    if(values.size() > 1) {
      throw HttpException(Status::BAD_REQUEST);
    }
    return std::string(trim(values.front()));
  }
  case ApiKeyLocation::QUERY: {
    std::optional<std::string_view> value = request.getQueryParameter(_name);
    if(!value) {
      return std::nullopt;
    }
    return std::string(*value);
  }
  case ApiKeyLocation::COOKIE:
    // cookie-string = cookie-pair *( ";" SP cookie-pair ), cookie-pair = name "=" ["] value ["]
    for(std::string_view header : request.getHeaders().getAll(anch::rest::header::COOKIE)) {
      while(!header.empty()) {
	const std::size_t end = std::min(header.find(';'), header.size());
	const std::string_view pair = trim(header.substr(0, end));
	header.remove_prefix(std::min(end + 1, header.size()));
	const std::size_t equal = pair.find('=');
	if(equal == std::string_view::npos || pair.substr(0, equal) != _name) {
	  continue;
	}
	std::string_view value = pair.substr(equal + 1);
	if(value.size() >= 2 && value.front() == '"' && value.back() == '"') {
	  value = value.substr(1, value.size() - 2);
	}
	return std::string(value);
      }
    }
    return std::nullopt;
  }
  return std::nullopt;
}

std::optional<Principal>
ApiKeyAuthenticator::authenticate(std::string_view credentials) const {
  if(credentials.empty()) {
    return std::nullopt;
  }
  std::optional<Principal> principal = _check(credentials);
  if(principal) {
    principal->scheme = _scheme;
  }
  return principal;
}

std::string
ApiKeyAuthenticator::challenge() const {
  static constexpr std::string_view LOCATIONS[] = {"header", "query", "cookie"};
  return "ApiKey name=\"" + _name + "\", in=\"" + std::string(LOCATIONS[static_cast<std::size_t>(_location)]) + '"';
}
// API key -

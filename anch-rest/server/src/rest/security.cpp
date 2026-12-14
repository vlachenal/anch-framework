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

#include "crypto/bytes.hpp"

#include "rest/httpException.hpp"

using anch::rest::Authenticator;
using anch::rest::BasicAuthenticator;
using anch::rest::BasicCheck;
using anch::rest::BearerAuthenticator;
using anch::rest::BearerCheck;
using anch::rest::HttpException;
using anch::rest::Principal;
using anch::rest::SecurityContext;
using anch::rest::Status;

namespace {

  /*! Principal of the current thread */
  thread_local const Principal* currentPrincipal = nullptr;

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

// Principal +
bool
Principal::hasRole(std::string_view role) const {
  return roles.contains(role);
}
// Principal -

// Security context +
SecurityContext::Scope::Scope(const Principal* principal) noexcept: _previous(currentPrincipal) {
  currentPrincipal = principal;
}

SecurityContext::Scope::~Scope() noexcept {
  currentPrincipal = _previous;
}

const Principal*
SecurityContext::current() noexcept {
  return currentPrincipal;
}

const Principal&
SecurityContext::principal() {
  if(currentPrincipal == nullptr) {
    throw HttpException(Status::UNAUTHORIZED);
  }
  return *currentPrincipal;
}
// Security context -

// Authenticator +
Authenticator::~Authenticator() {
  // Nothing to do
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

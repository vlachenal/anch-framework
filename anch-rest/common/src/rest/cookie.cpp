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
#include "rest/cookie.hpp"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <string_view>

using anch::rest::SameSite;
using anch::rest::SetCookie;

namespace {

  /*! Maximum size of name and value: browsers ignore larger cookies */
  constexpr std::size_t MAX_SIZE = 4096;

  /*!
   * Check if a character is a letter or a digit (ASCII)
   *
   * \param c the character
   *
   * \return \c true for a letter or a digit
   */
  constexpr bool
  isAlphaNum(char c) noexcept {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
  }

  /*!
   * Check a cookie name (RFC 9110 token)
   *
   * \param name the name
   *
   * \return \c true when it is valid
   */
  bool
  isName(std::string_view name) noexcept {
    return !name.empty() && std::all_of(name.begin(), name.end(), [](char c) {
      return isAlphaNum(c) || std::string_view("!#$%&'*+-.^_`|~").find(c) != std::string_view::npos;
    });
  }

  /*!
   * Check a cookie value (RFC 6265 cookie-octet): no control character, space, double quote, comma, semicolon nor
   * backslash
   *
   * \param value the value
   *
   * \return \c true when it is valid
   */
  bool
  isValue(std::string_view value) noexcept {
    return std::all_of(value.begin(), value.end(), [](char c) {
      return c > 0x20 && c < 0x7f && c != '"' && c != ',' && c != ';' && c != '\\';
    });
  }

  /*!
   * Check a path: absolute, without control character nor semicolon
   *
   * \param path the path
   *
   * \return \c true when it is valid
   */
  bool
  isPath(std::string_view path) noexcept {
    return path.starts_with('/') && std::all_of(path.begin(), path.end(), [](char c) {
      return c >= 0x20 && c < 0x7f && c != ';';
    });
  }

  /*!
   * Check a domain
   *
   * \param domain the domain
   *
   * \return \c true when it is valid
   */
  bool
  isDomain(std::string_view domain) noexcept {
    return !domain.empty() && std::all_of(domain.begin(), domain.end(), [](char c) {
      return isAlphaNum(c) || c == '-' || c == '.';
    });
  }

  /*!
   * Check a name prefix: browsers ignore case
   *
   * \param name the name
   * \param prefix the prefix, in lower case
   *
   * \return \c true when the name has this prefix
   */
  bool
  hasPrefix(std::string_view name, std::string_view prefix) noexcept {
    return name.size() >= prefix.size() && std::equal(prefix.begin(), prefix.end(), name.begin(), [](char expected, char c) {
      return expected == (c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c);
    });
  }

  /*!
   * Name of a \c SameSite value
   *
   * \param sameSite the value
   *
   * \return the name
   */
  std::string_view
  toString(SameSite sameSite) noexcept {
    switch(sameSite) {
    case SameSite::STRICT:
      return "Strict";
    case SameSite::NONE:
      return "None";
    case SameSite::LAX:
      break;
    }
    return "Lax";
  }

}

SetCookie
SetCookie::expired() const {
  SetCookie cookie = *this;
  cookie.value.clear();
  cookie.maxAge = std::chrono::seconds(0);
  return cookie;
}

std::string
SetCookie::format() const {
  if(!isName(name)) {
    throw std::invalid_argument("Invalid cookie name");
  }
  if(!isValue(value)) {
    throw std::invalid_argument("Cookie '" + name + "': invalid character in the value");
  }
  if(name.size() + value.size() > MAX_SIZE) {
    throw std::invalid_argument("Cookie '" + name + "': more than 4096 bytes");
  }
  if(!isPath(path)) {
    throw std::invalid_argument("Cookie '" + name + "': invalid path");
  }
  if(domain && !isDomain(*domain)) {
    throw std::invalid_argument("Cookie '" + name + "': invalid domain");
  }
  if(maxAge && maxAge->count() < 0) {
    throw std::invalid_argument("Cookie '" + name + "': negative lifetime");
  }
  if(!secure && (sameSite == SameSite::NONE || hasPrefix(name, "__secure-") || hasPrefix(name, "__host-"))) {
    throw std::invalid_argument("Cookie '" + name + "': Secure is required");
  }
  if(hasPrefix(name, "__host-") && (domain || path != "/")) {
    throw std::invalid_argument("Cookie '" + name + "': path / without domain is required");
  }
  std::string res = name + '=' + value;
  if(domain) {
    res += "; Domain=" + *domain;
  }
  res += "; Path=" + path;
  if(maxAge) {
    res += "; Max-Age=" + std::to_string(maxAge->count());
  }
  if(secure) {
    res += "; Secure";
  }
  if(httpOnly) {
    res += "; HttpOnly";
  }
  res += "; SameSite=";
  res += toString(sameSite);
  return res;
}

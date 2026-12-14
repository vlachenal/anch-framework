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
#include "rest/auth.hpp"

#include "rest/headers.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

using anch::rest::Filter;
using anch::rest::Next;
using anch::rest::Request;
using anch::rest::Response;
using anch::rest::TokenProvider;

namespace {

  Filter
  authorization(std::string value) {
    return [value = std::move(value)](Request& request, const Next& next) -> Response {
      request.getHeaders().set(anch::rest::header::AUTHORIZATION, value);
      return next(request);
    };
  }

  bool
  hasControl(std::string_view value) noexcept {
    return std::any_of(value.begin(), value.end(), [](char c) {
      const auto byte = static_cast<unsigned char>(c);
      return byte < 0x20 || byte == 0x7f;
    });
  }

  /*!
   * Check token syntax: b64token = 1*( ALPHA / DIGIT / "-" / "." / "_" / "~" / "+" / "/" ) *"="
   *
   * \param token the token
   *
   * \throw std::invalid_argument invalid token
   */
  void
  checkToken(std::string_view token) {
    const std::size_t end = token.find_last_not_of('=');
    if(end == std::string_view::npos
       || !std::all_of(token.begin(), token.begin() + static_cast<std::ptrdiff_t>(end + 1), [](char c) {
	 return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')
	   || c == '-' || c == '.' || c == '_' || c == '~' || c == '+' || c == '/';
       })) {
      throw std::invalid_argument("Invalid bearer token");
    }
  }

}

std::string
anch::rest::base64Encode(std::string_view value) {
  static constexpr std::string_view ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string res;
  res.reserve((value.size() + 2) / 3 * 4);
  std::size_t i = 0;
  for(; i + 2 < value.size() ; i += 3) {
    const uint32_t block = (static_cast<uint32_t>(static_cast<unsigned char>(value[i])) << 16)
      | (static_cast<uint32_t>(static_cast<unsigned char>(value[i + 1])) << 8)
      | static_cast<uint32_t>(static_cast<unsigned char>(value[i + 2]));
    res += ALPHABET[(block >> 18) & 0x3F];
    res += ALPHABET[(block >> 12) & 0x3F];
    res += ALPHABET[(block >> 6) & 0x3F];
    res += ALPHABET[block & 0x3F];
  }
  const std::size_t rest = value.size() - i;
  if(rest > 0) {
    uint32_t block = static_cast<uint32_t>(static_cast<unsigned char>(value[i])) << 16;
    if(rest == 2) {
      block |= static_cast<uint32_t>(static_cast<unsigned char>(value[i + 1])) << 8;
    }
    res += ALPHABET[(block >> 18) & 0x3F];
    res += ALPHABET[(block >> 12) & 0x3F];
    res += (rest == 2) ? ALPHABET[(block >> 6) & 0x3F] : '=';
    res += '=';
  }
  return res;
}

Filter
anch::rest::basicAuth(std::string_view user, std::string_view password) {
  if(user.find(':') != std::string_view::npos || hasControl(user) || hasControl(password)) {
    throw std::invalid_argument("Invalid Basic credentials: user with ':' or control characters");
  }
  std::string credentials(user);
  credentials += ':';
  credentials += password;
  return authorization("Basic " + anch::rest::base64Encode(credentials));
}

Filter
anch::rest::bearerAuth(std::string_view token) {
  checkToken(token);
  return authorization("Bearer " + std::string(token));
}

Filter
anch::rest::bearerAuth(TokenProvider provider) {
  if(!provider) {
    throw std::invalid_argument("Bearer authentication: no token provider");
  }
  return [provider = std::move(provider)](Request& request, const Next& next) -> Response {
    const std::string token = provider();
    checkToken(token);
    request.getHeaders().set(anch::rest::header::AUTHORIZATION, "Bearer " + token);
    return next(request);
  };
}

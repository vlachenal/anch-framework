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
#include "rest/securityContext.hpp"

#include "crypto/b2t/base64.hpp"

#include <algorithm>
#include <exception>
#include <istream>
#include <stdexcept>
#include <utility>

using anch::rest::Filter;
using anch::rest::Next;
using anch::rest::RenewableToken;
using anch::rest::Request;
using anch::rest::Response;
using anch::rest::Status;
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

  /*!
   * Set \c Authorization header
   *
   * \param request the request
   * \param token the token
   *
   * \throw std::invalid_argument invalid token
   */
  void
  setBearer(Request& request, const std::string& token) {
    checkToken(token);
    request.getHeaders().set(anch::rest::header::AUTHORIZATION, "Bearer " + token);
  }

  /*!
   * Send request with a renewable token, and send it again with another token when this one is refused
   *
   * \param request the request
   * \param next the next filters and the transport
   * \param provider the token
   *
   * \return the response
   */
  Response
  sendRenewable(Request& request, const Next& next, RenewableToken& provider) {
    const std::string token = provider.get();
    setBearer(request, token);
    std::istream* const body = request.hasBody() ? &request.getBody() : nullptr;
    const std::istream::pos_type start = body == nullptr ? std::istream::pos_type(0) : body->tellg();
    Response response = next(request);
    if(response.getStatus() != Status::UNAUTHORIZED) {
      return response;
    }
    provider.invalidate(token);
    if(body != nullptr) {
      // Body which can not be read again, or replaced by a next filter (which would transform it twice)
      if(start == std::istream::pos_type(-1) || !request.hasBody() || &request.getBody() != body) {
	return response;
      }
      body->clear();
      if(!body->seekg(start)) {
	return response;
      }
    }
    std::string renewed;
    try {
      renewed = provider.get();
    } catch(const std::exception&) {
      return response; // answer of the server ; the next request raises the error
    }
    if(renewed == token) {
      return response;
    }
    setBearer(request, renewed);
    return next(request);
  }

  /*!
   * Propagate the token of the request being served, unless the request already has an authorization
   *
   * \param request the request
   *
   * \return \c true when the request has an authorization
   */
  bool
  propagate(Request& request) {
    if(request.getHeaders().has(anch::rest::header::AUTHORIZATION)) {
      return true;
    }
    const anch::rest::Principal* principal = anch::rest::SecurityContext::current();
    if(principal == nullptr || principal->token.empty()) {
      return false;
    }
    setBearer(request, principal->token);
    return true;
  }

}

// RenewableToken +
RenewableToken::~RenewableToken() {
  // Nothing to do
}
// RenewableToken -

Filter
anch::rest::basicAuth(std::string_view user, std::string_view password) {
  if(user.find(':') != std::string_view::npos || hasControl(user) || hasControl(password)) {
    throw std::invalid_argument("Invalid Basic credentials: user with ':' or control characters");
  }
  std::string credentials(user);
  credentials += ':';
  credentials += password;
  return authorization("Basic " + anch::crypto::Base64::encode(credentials));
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
    setBearer(request, provider());
    return next(request);
  };
}

Filter
anch::rest::bearerAuth(std::shared_ptr<RenewableToken> token) {
  if(!token) {
    throw std::invalid_argument("Bearer authentication: no token");
  }
  return [token = std::move(token)](Request& request, const Next& next) -> Response {
    return sendRenewable(request, next, *token);
  };
}

Filter
anch::rest::propagateAuth(TokenProvider fallback) {
  return [fallback = std::move(fallback)](Request& request, const Next& next) -> Response {
    if(!propagate(request) && fallback) {
      const std::string token = fallback();
      if(!token.empty()) {
	setBearer(request, token);
      }
    }
    return next(request);
  };
}

Filter
anch::rest::propagateAuth(std::shared_ptr<RenewableToken> fallback) {
  if(!fallback) {
    throw std::invalid_argument("Authentication propagation: no token");
  }
  return [fallback = std::move(fallback)](Request& request, const Next& next) -> Response {
    return propagate(request) ? next(request) : sendRenewable(request, next, *fallback);
  };
}

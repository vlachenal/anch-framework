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
#include "rest/oidc/error.hpp"

#include <algorithm>
#include <utility>

using anch::rest::Status;
using anch::rest::oidc::OidcError;
using anch::rest::oidc::Reason;

namespace {

  /*!
   * Response status of a reason
   *
   * \param reason the reason
   *
   * \return the status
   */
  Status
  statusOf(Reason reason) noexcept {
    switch(reason) {
    case Reason::REFUSED:
    case Reason::TOKEN:
      return Status::FORBIDDEN;
    case Reason::UNAVAILABLE:
      return Status::SERVICE_UNAVAILABLE;
    case Reason::RETURN_TO:
    case Reason::STATE:
    case Reason::RESPONSE:
      break;
    }
    return Status::BAD_REQUEST;
  }

  /*!
   * Message of a reason: it is sent to the browser
   *
   * \param reason the reason
   *
   * \return the message
   */
  const char*
  messageOf(Reason reason) noexcept {
    switch(reason) {
    case Reason::RETURN_TO:
      return "Invalid return address";
    case Reason::STATE:
      return "Unknown or expired login, please try again";
    case Reason::REFUSED:
      return "Login refused by the identity provider";
    case Reason::RESPONSE:
      return "Invalid answer of the identity provider";
    case Reason::TOKEN:
      return "Login refused";
    case Reason::UNAVAILABLE:
      break;
    }
    return "The identity provider is not available";
  }

  /*!
   * Replace control characters: details are written in logs
   *
   * \param text the text
   *
   * \return the text without control characters
   */
  std::string
  printable(std::string text) {
    std::replace_if(text.begin(), text.end(), [](char c) {
      const auto byte = static_cast<unsigned char>(c);
      return byte < 0x20 || byte == 0x7f;
    }, ' ');
    return text;
  }

}

OidcError::OidcError(Reason reason, std::string detail, std::string code):
  HttpException(statusOf(reason), messageOf(reason)),
  _reason(reason),
  _detail(printable(std::move(detail))),
  _code(printable(std::move(code))) {
  // Nothing to do
}

Reason
OidcError::getReason() const noexcept {
  return _reason;
}

const std::string&
OidcError::getDetail() const noexcept {
  return _detail;
}

const std::string&
OidcError::getCode() const noexcept {
  return _code;
}

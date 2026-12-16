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

#include <algorithm>
#include <utility>

using anch::rest::oauth2::OAuth2Error;

namespace {

  /*!
   * Replace control characters: texts of the server are written in logs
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

  std::string
  message(const std::string& code, const std::string& description) {
    std::string res = "OAuth 2.0 error";
    if(!code.empty()) {
      res += ' ' + printable(code);
    }
    if(!description.empty()) {
      res += ": " + printable(description);
    }
    return res;
  }

}

OAuth2Error::OAuth2Error(std::string code, std::string description):
  std::runtime_error(message(code, description)),
  _code(printable(std::move(code))),
  _description(printable(std::move(description))) {
  // Nothing to do
}

const std::string&
OAuth2Error::getCode() const noexcept {
  return _code;
}

const std::string&
OAuth2Error::getDescription() const noexcept {
  return _description;
}

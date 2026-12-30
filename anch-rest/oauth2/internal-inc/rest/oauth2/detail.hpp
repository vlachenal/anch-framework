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
#pragma once

#include <exception>
#include <optional>
#include <sstream>
#include <string>

#include "codec/json.hpp"
#include "rest/response.hpp"

namespace anch::rest::oauth2::detail {

  /*!
   * Read a JSON answer of a provider. Errors of anch-json are not reported: they quote the document, which can contain
   * tokens.
   *
   * \tparam T the document type
   *
   * \param response the answer
   *
   * \return the document, empty when it is not valid
   */
  template<typename T>
  std::optional<T>
  readJson(const anch::rest::Response& response) {
    T value;
    std::istringstream input(response.content());
    try {
      anch::codec::Json::deserialize(value, input, anch::codec::Side::CLIENT);
    } catch(const std::exception&) {
      return std::nullopt;
    }
    return value;
  }

}  // anch::rest::oauth2::detail

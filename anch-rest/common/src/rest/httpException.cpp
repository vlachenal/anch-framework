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
#include "rest/httpException.hpp"

using anch::rest::Headers;
using anch::rest::HttpException;
using anch::rest::Status;

HttpException::HttpException(Status status, const std::string& message):
  std::runtime_error(message),
  _status(status),
  _headers() {
  // Nothing to do
}

Status
HttpException::getStatus() const noexcept {
  return _status;
}

const Headers&
HttpException::getHeaders() const noexcept {
  return _headers;
}

HttpException&
HttpException::header(std::string_view name, std::string_view value) {
  _headers.add(name, value);
  return *this;
}

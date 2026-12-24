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
#include "yaml/mappingError.hpp"
#include "yaml/mappingOptions.hpp"

using anch::yaml::ErrorCode;
using anch::yaml::MappingError;

anch::yaml::MappingOptions anch::yaml::DEFAULT_MAPPING_OPTIONS;

// Constructors +
MappingError::MappingError(ErrorCode code, std::string_view message, std::size_t line, std::size_t column):
  std::exception(), _code(code), _line(line), _column(column),
  _message("line " + std::to_string(line) + ", column " + std::to_string(column) + ": ") {
  _message += message;
}
// Constructors -

// Methods +
const char*
MappingError::what() const noexcept {
  return _message.c_str();
}
// Methods -

// Accessors +
ErrorCode
MappingError::getErrorCode() const noexcept {
  return _code;
}

std::size_t
MappingError::getLine() const noexcept {
  return _line;
}

std::size_t
MappingError::getColumn() const noexcept {
  return _column;
}
// Accessors -

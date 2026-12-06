/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2012 Vincent Lachenal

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
#include "xml/mappingError.hpp"
#include "xml/mappingOptions.hpp"

using anch::xml::ErrorCode;
using anch::xml::MappingError;

anch::xml::MappingOptions anch::xml::DEFAULT_MAPPING_OPTIONS;

// Constructors +
MappingError::MappingError(ErrorCode code, std::string_view message):
  std::exception(), _code(code), _line(0), _column(0), _message(message) {
  // Nothing to do
}

MappingError::MappingError(ErrorCode code, std::string_view message, std::size_t line, std::size_t column):
  std::exception(), _code(code), _line(line), _column(column),
  _message("line " + std::to_string(line) + ", column " + std::to_string(column) + ": " + std::string(message)) {
  // Nothing to do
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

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

// Internal header: YAML documents (not installed)

#include <string>
#include <string_view>

#include "json/mappingError.hpp"

namespace anch::oas::detail {

  /*!
   * Convert a YAML document to JSON
   *
   * \param yaml the text of the document
   *
   * \return the JSON text
   *
   * \throw anch::yaml::MappingError invalid document, or document with merge keys
   * \throw std::invalid_argument anch-oas has been built without anch-yaml
   */
  std::string yamlToJson(std::string_view yaml);

  /*!
   * Raise the error found in the JSON text of a YAML document, at the position of its value in the YAML text
   *
   * \param yaml the text of the document
   * \param error the error: the path of its value is the same in both texts
   *
   * \throw anch::yaml::MappingError always
   */
  [[noreturn]] void throwYamlError(std::string_view yaml, const anch::json::MappingError& error);

}  // anch::oas::detail

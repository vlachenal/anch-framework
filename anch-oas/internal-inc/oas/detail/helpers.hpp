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

// Internal header: helpers of the OpenAPI generator (not installed)

#include <optional>
#include <string>

#include "oas/detail/model.hpp"

namespace anch::oas::detail {

  /*!
   * Media type without parameters, in lower case
   *
   * \param mediaType the media type
   *
   * \return the media type
   */
  std::string baseMediaType(const std::string& mediaType);

  /*!
   * Check if a media type is XML ( \c application/xml or \c text/xml , codecs of anch-codec-xml)
   *
   * \param mediaType the media type
   *
   * \return \c true for XML
   */
  bool isXmlMediaType(const std::string& mediaType);

  /*!
   * Generated type (model or enumeration)
   *
   * \param cpp the type name
   * \param model \c true for model, \c false for enumeration
   * \param nullable \c null is allowed
   *
   * \return the type
   */
  Type generatedType(const std::string& cpp, bool model, bool nullable);

  /*!
   * Schema description (description or title)
   *
   * \param schema the schema
   *
   * \return the description
   */
  std::string describe(const Schema& schema);

  /*!
   * Join description and remark
   *
   * \param description the description
   * \param remark the remark
   *
   * \return the documentation
   */
  std::string document(const std::string& description, const std::string& remark);

  /*!
   * Check if JSON number is written as an integer (without fraction nor exponent)
   *
   * \param text the JSON number
   *
   * \return \c true for integer
   */
  bool isIntegerText(const std::string& text);

  /*!
   * JSON number value
   *
   * \param text the JSON number
   *
   * \return the value
   */
  long double numberValue(const std::string& text);

  /*!
   * Check that JSON number can be written as a C++ literal: integers which fit in \c int64_t or \c uint64_t ,
   * other numbers in \c double range (a literal outside this range does not compile with \c -Werror )
   *
   * \param text the JSON number
   *
   * \return \c true when the number can be written by \ref numberLiteral
   */
  bool representable(const std::string& text);

  /*!
   * C++ number literal from JSON number (JSON numbers are valid C++ literals, except integers which do not fit in
   * \c int64_t : they are written as unsigned or floating point numbers)
   *
   * \param text the JSON number
   *
   * \return the C++ literal
   */
  std::string numberLiteral(const std::string& text);

  /*!
   * C++ literal of an allowed value: number of the type of the property, as it is in an initializer list (a literal of
   * another type which is not exactly a value of this type does not compile)
   *
   * \param text the JSON number
   * \param cpp the C++ type ( \c int32_t , \c int64_t , \c float or \c double )
   *
   * \return the C++ literal, \c std::nullopt when the number is outside the range of the type
   */
  std::optional<std::string> allowedLiteral(const std::string& text, const std::string& cpp);

  /*!
   * Check if JSON number is in C++ integer type range
   *
   * \param text the JSON number
   * \param cpp the C++ integer type ( \c int32_t or \c int64_t )
   *
   * \return \c true when number is in range
   */
  bool inRange(const std::string& text, const std::string& cpp);

  /*!
   * Decode JSON pointer token ( \c ~1 → \c / , \c ~0 → \c ~ )
   *
   * \param token the token
   *
   * \return the decoded token
   */
  std::string decodePointer(const std::string& token);

}  // anch::oas::detail

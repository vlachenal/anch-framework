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
#include "oas/detail/helpers.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>

using anch::oas::Schema;

std::string
anch::oas::detail::baseMediaType(const std::string& mediaType) {
  std::string type = mediaType.substr(0, mediaType.find(';'));
  while(!type.empty() && type.back() == ' ') {
    type.pop_back();
  }
  std::transform(type.begin(), type.end(), type.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return type;
}

bool
anch::oas::detail::isXmlMediaType(const std::string& mediaType) {
  const std::string type = baseMediaType(mediaType);
  return type == "application/xml" || type == "text/xml";
}

anch::oas::detail::Type
anch::oas::detail::generatedType(const std::string& cpp, bool model, bool nullable) {
  Type type;
  type.cpp = cpp;
  type.model = model;
  type.enumeration = !model;
  type.nullable = nullable;
  return type;
}

std::string
anch::oas::detail::describe(const Schema& schema) {
  return schema.description.value_or(schema.title.value_or(""));
}

std::string
anch::oas::detail::document(const std::string& description, const std::string& remark) {
  if(remark.empty()) {
    return description;
  }
  if(description.empty()) {
    return remark;
  }
  return description + "\n\n" + remark;
}

bool
anch::oas::detail::isIntegerText(const std::string& text) {
  return text.find_first_of(".eE") == std::string::npos;
}

long double
anch::oas::detail::numberValue(const std::string& text) {
  long double value = 0.0L;
  std::from_chars(text.data(), text.data() + text.size(), value);
  return value;
}

bool
anch::oas::detail::representable(const std::string& text) {
  const char* end = text.data() + text.size();
  if(isIntegerText(text)) {
    int64_t signedValue = 0;
    uint64_t unsignedValue = 0;
    if(std::from_chars(text.data(), end, signedValue).ec == std::errc()
       || std::from_chars(text.data(), end, unsignedValue).ec == std::errc()) {
      return true;
    }
  }
  double value = 0.0;
  auto res = std::from_chars(text.data(), end, value);
  return res.ec == std::errc() && res.ptr == end && std::isfinite(value);
}

std::string
anch::oas::detail::numberLiteral(const std::string& text) {
  if(!isIntegerText(text)) {
    return text;
  }
  if(text == "-9223372036854775808") { // 9223372036854775808 does not fit in int64_t
    return "(-9223372036854775807 - 1)";
  }
  int64_t signedValue = 0;
  if(std::from_chars(text.data(), text.data() + text.size(), signedValue).ec == std::errc()) {
    return text;
  }
  uint64_t unsignedValue = 0;
  if(std::from_chars(text.data(), text.data() + text.size(), unsignedValue).ec == std::errc()) {
    return text + "u";
  }
  return text + ".0";
}

std::optional<std::string>
anch::oas::detail::allowedLiteral(const std::string& text, const std::string& cpp) {
  if(!representable(text)) {
    return std::nullopt;
  }
  if(cpp == "int32_t" || cpp == "int64_t") {
    return (isIntegerText(text) && inRange(text, cpp)) ? std::optional(numberLiteral(text)) : std::nullopt;
  }
  const std::string literal = isIntegerText(text) ? text + ".0" : text;
  if(cpp != "float") {
    return literal;
  }
  float value = 0.0F;
  if(std::from_chars(text.data(), text.data() + text.size(), value).ec != std::errc()) {
    return std::nullopt;
  }
  return literal + "F";
}

bool
anch::oas::detail::inRange(const std::string& text, const std::string& cpp) {
  long double value = numberValue(text);
  if(cpp == "int32_t") {
    return value >= static_cast<long double>(INT32_MIN) && value <= static_cast<long double>(INT32_MAX);
  }
  return value >= static_cast<long double>(INT64_MIN) && value <= static_cast<long double>(INT64_MAX);
}

std::string
anch::oas::detail::decodePointer(const std::string& token) {
  std::string res;
  for(std::size_t i = 0 ; i < token.size() ; ++i) {
    if(token[i] == '~' && i + 1 < token.size() && (token[i + 1] == '0' || token[i + 1] == '1')) {
      res += (token[i + 1] == '0') ? '~' : '/';
      ++i;
    } else {
      res += token[i];
    }
  }
  return res;
}

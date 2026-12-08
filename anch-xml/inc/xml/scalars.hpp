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
#pragma once

#include <charconv>
#include <cmath>
#include <concepts>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

#include "mapping.hpp"

#ifdef ANCH_UUID
#include "uuid.hpp"
#endif
#ifdef ANCH_DATE
#include "date/date.hpp"
#include "date/dateTime.hpp"
#include "date/offsetTime.hpp"
#include "date/rfc3339.hpp"
#include "date/time.hpp"
#endif

namespace anch::xml {

  /*!
   * \brief Scalar value of the objects mapping: text of an element or of an attribute
   *
   * Strings ( \c xs:string ), booleans ( \c xs:boolean ), integers ( \c xs:byte to \c xs:long , \c xs:unsignedByte
   * to \c xs:unsignedLong ), floating point numbers ( \c xs:float , \c xs:double ), UUID and dates (with
   * \c ANCH_UUID and \c ANCH_DATE : \c xs:dateTime , \c xs:date , \c xs:time ) and the types of a
   * \c anch::ScalarMapping (enumerations, value types).
   *
   * \since 0.4
   */
  template<typename V>
  concept Scalar = std::same_as<V, std::string> || std::same_as<V, bool>
    || (std::integral<V> && !std::same_as<V, char> && !std::same_as<V, wchar_t> && !std::same_as<V, char8_t>
	&& !std::same_as<V, char16_t> && !std::same_as<V, char32_t>)
    || std::floating_point<V>
#ifdef ANCH_UUID
    || std::same_as<V, anch::UUID>
#endif
#ifdef ANCH_DATE
    || std::same_as<V, anch::date::DateTime> || std::same_as<V, anch::date::Date> || std::same_as<V, anch::date::Time>
    || std::same_as<V, anch::date::OffsetTime>
#endif
    || anch::MappedScalar<V>
    ;

}  // anch::xml

namespace anch::xml::detail {

  /*!
   * Check if a character is an XML white space
   *
   * \param c the character
   *
   * \return \c true for space, tabulation, line feed and carriage return
   */
  constexpr bool
  isSpace(char c) noexcept {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
  }

  /*!
   * Remove the leading and trailing white spaces
   *
   * \param text the text
   *
   * \return the trimmed text
   */
  constexpr std::string_view
  trim(std::string_view text) noexcept {
    while(!text.empty() && isSpace(text.front())) {
      text.remove_prefix(1);
    }
    while(!text.empty() && isSpace(text.back())) {
      text.remove_suffix(1);
    }
    return text;
  }

  /*!
   * Collapse the white spaces of a text ( \c whiteSpace \c collapse of XSD)
   *
   * \param text the text
   *
   * \return the collapsed text
   */
  inline std::string
  collapse(std::string_view text) {
    std::string res;
    res.reserve(text.size());
    bool space = false;
    for(char c : trim(text)) {
      if(isSpace(c)) {
	space = true;
	continue;
      }
      if(space) {
	res += ' ';
	space = false;
      }
      res += c;
    }
    return res;
  }

  /*!
   * Parse a scalar value (values other than strings are trimmed first, as \c whiteSpace \c collapse of XSD)
   *
   * \param text the text
   * \param value the value
   *
   * \return \c false when the text is not a valid value
   */
  template<anch::xml::Scalar V>
  bool
  parse(std::string_view text, V& value) {
    if constexpr (std::same_as<V, std::string>) {
      value.assign(text);
      return true;
    } else {
      text = trim(text);
      if constexpr (anch::MappedScalar<V>) {
	try {
	  value = anch::scalarFromString<V>(text);
	  return true;
	} catch(const std::invalid_argument&) {
	  return false;
	}
      } else if constexpr (std::same_as<V, bool>) {
	if(text == "true" || text == "1") {
	  value = true;
	  return true;
	}
	if(text == "false" || text == "0") {
	  value = false;
	  return true;
	}
	return false;
      } else if constexpr (std::integral<V>) {
	if(text.size() > 1 && text.front() == '+' && text[1] != '-') {
	  text.remove_prefix(1);
	}
	const char* end = text.data() + text.size();
	const std::from_chars_result res = std::from_chars(text.data(), end, value);
	return !text.empty() && res.ec == std::errc() && res.ptr == end;
      } else if constexpr (std::floating_point<V>) {
	if(text == "INF" || text == "+INF") {
	  value = std::numeric_limits<V>::infinity();
	  return true;
	}
	if(text == "-INF") {
	  value = -std::numeric_limits<V>::infinity();
	  return true;
	}
	if(text == "NaN") {
	  value = std::numeric_limits<V>::quiet_NaN();
	  return true;
	}
	if(text.size() > 1 && text.front() == '+' && text[1] != '-') {
	  text.remove_prefix(1);
	}
	for(char c : text) { // decimal or scientific notation only (no 'inf', 'nan', hexadecimal)
	  if(!((c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+' || c == 'e' || c == 'E')) {
	    return false;
	  }
	}
	const char* end = text.data() + text.size();
	const std::from_chars_result res = std::from_chars(text.data(), end, value);
	return !text.empty() && res.ec == std::errc() && res.ptr == end;
#ifdef ANCH_UUID
      } else if constexpr (std::same_as<V, anch::UUID>) {
	try {
	  value = anch::UUID::parseUUID(std::string(text));
	  return true;
	} catch(const std::invalid_argument&) {
	  return false;
	}
#endif
#ifdef ANCH_DATE
      } else if constexpr (std::same_as<V, anch::date::DateTime>) {
	try {
	  value = anch::date::rfc3339::parseDateTime(text);
	  return true;
	} catch(const std::invalid_argument&) {
	  return false;
	}
      } else if constexpr (std::same_as<V, anch::date::Date>) {
	try {
	  value = anch::date::rfc3339::parseDate(text);
	  return true;
	} catch(const std::invalid_argument&) {
	  return false;
	}
      } else if constexpr (std::same_as<V, anch::date::Time>) {
	try {
	  value = anch::date::rfc3339::parseTime(text);
	  return true;
	} catch(const std::invalid_argument&) {
	  return false;
	}
      } else if constexpr (std::same_as<V, anch::date::OffsetTime>) {
	try {
	  value = anch::date::rfc3339::parseFullTime(text);
	  return true;
	} catch(const std::invalid_argument&) {
	  return false;
	}
#endif
      } else {
	static_assert(sizeof(V) == 0, "Unsupported XML scalar type");
      }
    }
  }

  /*!
   * Format a scalar value
   *
   * \param value the value
   *
   * \return the text
   *
   * \throw std::invalid_argument value of a scalar mapping without text
   */
  template<anch::xml::Scalar V>
  std::string
  format(const V& value) {
    if constexpr (std::same_as<V, std::string>) {
      return value;
    } else if constexpr (anch::MappedScalar<V>) {
      return anch::scalarToString(value);
    } else if constexpr (std::same_as<V, bool>) {
      return value ? "true" : "false";
    } else if constexpr (std::integral<V>) {
      char buffer[32];
      const std::to_chars_result res = std::to_chars(buffer, buffer + sizeof(buffer), value);
      return std::string(buffer, res.ptr);
    } else if constexpr (std::floating_point<V>) {
      if(std::isnan(value)) {
	return "NaN";
      }
      if(std::isinf(value)) {
	return value > 0 ? "INF" : "-INF";
      }
      char buffer[64];
      const std::to_chars_result res = std::to_chars(buffer, buffer + sizeof(buffer), value);
      return std::string(buffer, res.ptr);
#ifdef ANCH_UUID
    } else if constexpr (std::same_as<V, anch::UUID>) {
      return value.toString();
#endif
#ifdef ANCH_DATE
    } else if constexpr (std::same_as<V, anch::date::DateTime>) {
      return anch::date::rfc3339::formatDateTime(value);
    } else if constexpr (std::same_as<V, anch::date::Date>) {
      return anch::date::rfc3339::formatDate(value);
    } else if constexpr (std::same_as<V, anch::date::Time>) {
      return anch::date::rfc3339::formatTime(value);
    } else if constexpr (std::same_as<V, anch::date::OffsetTime>) {
      return anch::date::rfc3339::formatFullTime(value);
#endif
    } else {
      static_assert(sizeof(V) == 0, "Unsupported XML scalar type");
    }
  }

}  // anch::xml::detail

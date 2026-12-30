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
#include "yaml/detail/schema.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>

#include "yaml/detail/chars.hpp"

using anch::yaml::EventType;
using anch::yaml::detail::Value;
using anch::yaml::detail::hexValue;
using anch::yaml::detail::isDigit;

namespace {

  // Numbers +
  /*!
   * Remove the decimal digits at the beginning of a text
   *
   * \return the digits
   */
  std::string_view
  takeDigits(std::string_view& text) noexcept {
    const auto end = std::ranges::find_if_not(text, isDigit);
    const std::string_view res(text.begin(), end);
    text.remove_prefix(res.size());
    return res;
  }

  /*!
   * Integer in base 8 or 16: exact up to 64 bits, nearest double beyond
   *
   * \param text the digits
   * \param bits the number of bits of a digit
   * \param buffer the buffer
   * \param value the value
   */
  void
  basedInteger(std::string_view text, unsigned bits, std::string& buffer, Value& value) {
    text.remove_prefix(std::min(text.find_first_not_of('0'), text.size()));
    uint64_t integer = 0;
    while(!text.empty() && (integer >> (64 - bits)) == 0) {
      integer = (integer << bits) | static_cast<uint64_t>(hexValue(text.front()));
      text.remove_prefix(1);
    }
    if(text.empty()) {
      buffer = std::to_string(integer);
    } else {
      // The other digits change only the exponent and the rounding, for which a single bit is enough
      integer |= (text.find_first_not_of('0') == std::string_view::npos) ? 0U : 1U;
      const std::size_t exponent = std::min<std::size_t>(text.size() * bits, std::numeric_limits<double>::max_exponent);
      const double real = std::ldexp(static_cast<double>(integer), static_cast<int>(exponent));
      if(std::isinf(real)) {
	buffer = ".inf";
      } else {
	char chars[32];
	buffer.assign(chars, std::to_chars(chars, chars + sizeof(chars), real).ptr);
      }
    }
    value.type = EventType::NUMBER;
    value.text = buffer;
    value.copied = true;
    value.integer = true;
  }

  /*!
   * Decimal number: [-+]? ( \. [0-9]+ | [0-9]+ ( \. [0-9]* )? ) ( [eE] [-+]? [0-9]+ )?
   *
   * \param text the text
   * \param buffer the buffer
   * \param value the value, not changed when the text is not a number
   */
  void
  decimal(std::string_view text, std::string& buffer, Value& value) {
    const bool sign = text.front() == '-' || text.front() == '+';
    std::string_view rest = text.substr(sign ? 1 : 0);
    std::string_view integer = takeDigits(rest);
    const bool point = rest.starts_with('.');
    std::string_view fraction;
    if(point) {
      rest.remove_prefix(1);
      fraction = takeDigits(rest);
    }
    const std::string_view exponent = rest;
    if(!rest.empty()) {
      if(rest.front() != 'e' && rest.front() != 'E') {
	return;
      }
      rest.remove_prefix(1);
      if(rest.starts_with('-') || rest.starts_with('+')) {
	rest.remove_prefix(1);
      }
      if(takeDigits(rest).empty() || !rest.empty()) {
	return;
      }
    }
    if(integer.empty() && fraction.empty()) {
      return;
    }
    value.type = EventType::NUMBER;
    value.integer = !point && exponent.empty();
    // JSON: no plus sign, no useless leading zero, digits on both sides of the decimal point
    if(text.front() == '+' || integer.empty() || (integer.size() > 1 && integer.front() == '0')
       || point != !fraction.empty()) {
      integer.remove_prefix(std::min(integer.find_first_not_of('0'), integer.size()));
      buffer = (text.front() == '-') ? "-" : "";
      buffer += integer.empty() ? "0" : integer;
      if(!fraction.empty()) {
	buffer += '.';
	buffer += fraction;
      }
      buffer += exponent;
      value.text = buffer;
      value.copied = true;
    }
  }

  /*!
   * Scalar which begins as a number
   *
   * \param text the text
   * \param buffer the buffer
   * \param value the value, not changed when the text is not a number
   */
  void
  number(std::string_view text, std::string& buffer, Value& value) {
    if(text.starts_with("0x") || text.starts_with("0o")) {
      const bool hexadecimal = text[1] == 'x';
      const std::string_view digits = text.substr(2);
      const auto valid = [hexadecimal](char c) { return hexValue(c) >= 0 && (hexadecimal || hexValue(c) < 8); };
      if(!digits.empty() && std::ranges::all_of(digits, valid)) {
	basedInteger(digits, hexadecimal ? 4 : 3, buffer, value);
      }
      return;
    }
    const bool sign = text.front() == '-' || text.front() == '+';
    const std::string_view name = text.substr(sign ? 1 : 0);
    if(name == ".inf" || name == ".Inf" || name == ".INF") {
      value.type = EventType::NUMBER;
      value.text = (text.front() == '-') ? "-.inf" : ".inf";
    } else if(text == ".nan" || text == ".NaN" || text == ".NAN") {
      value.type = EventType::NUMBER;
      value.text = ".nan";
    } else {
      decimal(text, buffer, value);
    }
  }
  // Numbers -

  // Names +
  /*!
   * Check if a number which is not in the range of doubles is too small: decimal exponent of its first digit
   *
   * \param text its JSON text
   *
   * \return \c true when it is too small, \c false when it is too large
   */
  bool
  isTooSmall(std::string_view text) noexcept {
    const std::size_t e = std::min(text.find_first_of("eE"), text.size());
    const std::size_t point = std::min(text.find('.'), e);
    int64_t exponent = 0;
    if(e < text.size()) {
      const bool negative = text[e + 1] == '-';
      const char* const first = text.data() + e + (text[e + 1] == '+' ? 2 : 1);
      if(std::from_chars(first, text.data() + text.size(), exponent).ec != std::errc()) {
	return negative;
      }
    }
    return static_cast<double>(exponent) + static_cast<double>(point)
      < static_cast<double>(text.find_first_of("123456789"));
  }

  /*!
   * Value of a number
   *
   * \param text its JSON text, or .inf, -.inf, .nan
   */
  double
  toDouble(std::string_view text) noexcept {
    constexpr double INFINITE = std::numeric_limits<double>::infinity();
    if(text == ".nan") {
      return std::numeric_limits<double>::quiet_NaN();
    }
    if(text.ends_with(".inf")) {
      return text.front() == '-' ? -INFINITE : INFINITE;
    }
    double res = 0.0;
    if(std::from_chars(text.data(), text.data() + text.size(), res).ec == std::errc::result_out_of_range) {
      if(isTooSmall(text)) {
	return 0.0;
      }
      return text.front() == '-' ? -INFINITE : INFINITE;
    }
    return res;
  }

  /*!
   * Text of a double in ECMAScript ( Number.prototype.toString )
   *
   * \param value the value
   */
  std::string
  toEcmaScript(double value) {
    if(std::isnan(value)) {
      return "NaN";
    }
    if(std::isinf(value)) {
      return value < 0 ? "-Infinity" : "Infinity";
    }
    if(value == 0) {
      return "0"; // -0 too
    }
    // Shortest digits: d.ddde+dd
    char chars[32];
    const std::to_chars_result shortest = std::to_chars(chars, chars + sizeof(chars), std::abs(value),
							std::chars_format::scientific);
    const std::string_view text(chars, shortest.ptr);
    const std::size_t e = text.find('e');
    std::string digits(1, text.front());
    if(e > 1) {
      digits += text.substr(2, e - 2);
    }
    int exponent = 0;
    std::from_chars(text.data() + e + (text[e + 1] == '+' ? 2 : 1), shortest.ptr, exponent);
    // Digits before the decimal point: fixed notation from 1e-6 to 1e21
    const int point = exponent + 1;
    const int size = static_cast<int>(digits.size());
    std::string res = value < 0 ? "-" : "";
    if(point > 21 || point < -5) {
      res += digits.front();
      if(size > 1) {
	res.append(1, '.').append(digits, 1);
      }
      res.append(exponent < 0 ? "e-" : "e+").append(std::to_string(std::abs(exponent)));
    } else if(point <= 0) {
      res.append("0.").append(static_cast<std::size_t>(-point), '0').append(digits);
    } else if(size <= point) {
      res.append(digits).append(static_cast<std::size_t>(point - size), '0');
    } else {
      digits.insert(static_cast<std::size_t>(point), 1, '.');
      res += digits;
    }
    return res;
  }
  // Names -

}

void
anch::yaml::detail::resolve(std::string_view text, std::string& buffer, Value& value) {
  // Fields are written one by one: a value is not built, then copied, for each scalar
  value.type = EventType::STRING;
  value.text = text;
  value.copied = false;
  value.integer = false;
  if(text.empty()) {
    value.type = EventType::VNULL;
    return;
  }
  switch(text.front()) {
  case '~':
    if(text.size() == 1) {
      value.type = EventType::VNULL;
    }
    break;
  case 'n':
  case 'N':
    if(text == "null" || text == "Null" || text == "NULL") {
      value.type = EventType::VNULL;
    }
    break;
  case 't':
  case 'T':
    if(text == "true" || text == "True" || text == "TRUE") {
      value.type = EventType::TRUE;
    }
    break;
  case 'f':
  case 'F':
    if(text == "false" || text == "False" || text == "FALSE") {
      value.type = EventType::FALSE;
    }
    break;
  case '0': case '1': case '2': case '3': case '4': case '5': case '6': case '7': case '8': case '9':
  case '-': case '+': case '.':
    number(text, buffer, value);
    break;
  default:
    break;
  }
  if(value.type != EventType::STRING && value.type != EventType::NUMBER) {
    value.text = "";
  }
}

Value
anch::yaml::detail::fieldName(const Value& value, std::string& buffer) {
  Value res = {.type = EventType::STRING, .text = value.text, .copied = value.copied};
  if(value.type == EventType::TRUE) {
    res.text = "true";
  } else if(value.type == EventType::FALSE) {
    res.text = "false";
  } else if(value.type == EventType::NUMBER) {
    if(value.text.find_first_of(".eE") != std::string_view::npos) {
      buffer = toEcmaScript(toDouble(value.text));
      res.text = buffer;
      res.copied = true;
    } else if(value.text == "-0") {
      res.text = "0";
    }
  }
  return res;
}

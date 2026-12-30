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
#include "xsd/detail/compiled.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>

using anch::xsd::WhiteSpace;
using anch::xsd::detail::Builtin;
using anch::xsd::detail::Decimal;
using anch::xsd::detail::Lexical;
using anch::xsd::detail::Primitive;
using anch::xsd::detail::Simple;
using anch::xsd::detail::Value;

namespace {

  constexpr WhiteSpace P = WhiteSpace::PRESERVE;
  constexpr WhiteSpace R = WhiteSpace::REPLACE;
  constexpr WhiteSpace C = WhiteSpace::COLLAPSE;

  const Builtin BUILTINS[] = {
    {"anySimpleType", Primitive::ANY, P},
    {"string", Primitive::STRING, P},
    {"normalizedString", Primitive::STRING, R},
    {"token", Primitive::STRING, C},
    {"language", Primitive::STRING, C, Lexical::LANGUAGE},
    {"NMTOKEN", Primitive::STRING, C, Lexical::NMTOKEN},
    {"Name", Primitive::STRING, C, Lexical::NAME},
    {"NCName", Primitive::STRING, C, Lexical::NCNAME},
    {"ID", Primitive::STRING, C, Lexical::NCNAME},
    {"IDREF", Primitive::STRING, C, Lexical::NCNAME},
    {"ENTITY", Primitive::STRING, C, Lexical::NCNAME},
    {"NMTOKENS", Primitive::STRING, C, Lexical::NONE, {}, {}, "NMTOKEN"},
    {"IDREFS", Primitive::STRING, C, Lexical::NONE, {}, {}, "IDREF"},
    {"ENTITIES", Primitive::STRING, C, Lexical::NONE, {}, {}, "ENTITY"},
    {"boolean", Primitive::BOOLEAN, C},
    {"decimal", Primitive::DECIMAL, C},
    {"integer", Primitive::DECIMAL, C, Lexical::INTEGER},
    {"nonPositiveInteger", Primitive::DECIMAL, C, Lexical::INTEGER, {}, "0"},
    {"negativeInteger", Primitive::DECIMAL, C, Lexical::INTEGER, {}, "-1"},
    {"long", Primitive::DECIMAL, C, Lexical::INTEGER, "-9223372036854775808", "9223372036854775807"},
    {"int", Primitive::DECIMAL, C, Lexical::INTEGER, "-2147483648", "2147483647"},
    {"short", Primitive::DECIMAL, C, Lexical::INTEGER, "-32768", "32767"},
    {"byte", Primitive::DECIMAL, C, Lexical::INTEGER, "-128", "127"},
    {"nonNegativeInteger", Primitive::DECIMAL, C, Lexical::INTEGER, "0", {}},
    {"unsignedLong", Primitive::DECIMAL, C, Lexical::INTEGER, "0", "18446744073709551615"},
    {"unsignedInt", Primitive::DECIMAL, C, Lexical::INTEGER, "0", "4294967295"},
    {"unsignedShort", Primitive::DECIMAL, C, Lexical::INTEGER, "0", "65535"},
    {"unsignedByte", Primitive::DECIMAL, C, Lexical::INTEGER, "0", "255"},
    {"positiveInteger", Primitive::DECIMAL, C, Lexical::INTEGER, "1", {}},
    {"float", Primitive::FLOAT, C},
    {"double", Primitive::FLOAT, C},
    {"duration", Primitive::DURATION, C},
    {"dateTime", Primitive::DATE_TIME, C},
    {"time", Primitive::TIME, C},
    {"date", Primitive::DATE, C},
    {"gYearMonth", Primitive::G_YEAR_MONTH, C},
    {"gYear", Primitive::G_YEAR, C},
    {"gMonthDay", Primitive::G_MONTH_DAY, C},
    {"gDay", Primitive::G_DAY, C},
    {"gMonth", Primitive::G_MONTH, C},
    {"hexBinary", Primitive::HEX_BINARY, C},
    {"base64Binary", Primitive::BASE64_BINARY, C},
    {"anyURI", Primitive::ANY_URI, C},
    {"QName", Primitive::QNAME, C}
  };

  // Lexical forms +
  bool
  isSpace(char c) noexcept {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
  }

  bool
  isDigit(char c) noexcept {
    return c >= '0' && c <= '9';
  }

  bool
  isAlpha(char c) noexcept {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
  }

  /*! Name start character (non ASCII characters are accepted) */
  bool
  isNameStart(char c) noexcept {
    return isAlpha(c) || c == '_' || (static_cast<unsigned char>(c) & 0x80) != 0;
  }

  bool
  isNameChar(char c) noexcept {
    return isNameStart(c) || isDigit(c) || c == '-' || c == '.';
  }

  /*! Fixed number of digits */
  bool
  digits(std::string_view text, std::size_t& index, std::size_t count, int& value) {
    value = 0;
    for(std::size_t i = 0 ; i < count ; ++i, ++index) {
      if(index >= text.size() || !isDigit(text[index])) {
	return false;
      }
      value = value * 10 + (text[index] - '0');
    }
    return true;
  }

  bool
  character(std::string_view text, std::size_t& index, char c) {
    if(index < text.size() && text[index] == c) {
      ++index;
      return true;
    }
    return false;
  }

  /*! Year: '-'? then 4 digits or more (no leading zero after 4 digits); leap year */
  bool
  year(std::string_view text, std::size_t& index, bool& leap) {
    character(text, index, '-');
    const std::size_t start = index;
    while(index < text.size() && isDigit(text[index])) {
      ++index;
    }
    const std::size_t count = index - start;
    if(count < 4 || (count > 4 && text[start] == '0')) {
      return false;
    }
    int last = 0; // the last 4 digits are enough: 10000 is a multiple of 400
    for(std::size_t i = index - 4 ; i < index ; ++i) {
      last = last * 10 + (text[i] - '0');
    }
    // Leap years: year % 400 == 0 or (year % 4 == 0 and year % 100 != 0); 10000 is a multiple of 400
    leap = (last % 4 == 0 && last % 100 != 0) || last % 400 == 0;
    return true;
  }

  int
  daysOf(int month, bool leap) noexcept {
    static constexpr int DAYS[] = {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return (month == 2 && !leap) ? 28 : DAYS[month - 1];
  }

  bool
  month(std::string_view text, std::size_t& index, int& value) {
    return digits(text, index, 2, value) && value >= 1 && value <= 12;
  }

  bool
  day(std::string_view text, std::size_t& index, int monthValue, bool leap) {
    int value = 0;
    return digits(text, index, 2, value) && value >= 1 && value <= daysOf(monthValue, leap);
  }

  /*! Time: hh:mm:ss(.s+)? (24:00:00 allowed) */
  bool
  time(std::string_view text, std::size_t& index) {
    int hour = 0;
    int minute = 0;
    int second = 0;
    if(!digits(text, index, 2, hour) || !character(text, index, ':') || !digits(text, index, 2, minute)
       || !character(text, index, ':') || !digits(text, index, 2, second)) {
      return false;
    }
    bool zero = true;
    if(character(text, index, '.')) {
      const std::size_t start = index;
      while(index < text.size() && isDigit(text[index])) {
	zero = zero && text[index] == '0';
	++index;
      }
      if(index == start) {
	return false;
      }
    }
    if(hour == 24) {
      return minute == 0 && second == 0 && zero;
    }
    return hour < 24 && minute < 60 && second < 60;
  }

  /*! Optional time zone: Z or (+|-)hh:mm, then the end of the value (not timezone: variable of time.h) */
  bool
  timeZone(std::string_view text, std::size_t& index) {
    if(index == text.size()) {
      return true;
    }
    if(character(text, index, 'Z')) {
      return index == text.size();
    }
    if(!character(text, index, '+') && !character(text, index, '-')) {
      return false;
    }
    int hour = 0;
    int minute = 0;
    return digits(text, index, 2, hour) && character(text, index, ':') && digits(text, index, 2, minute)
      && index == text.size() && minute < 60 && (hour < 14 || (hour == 14 && minute == 0));
  }

  bool
  validDate(std::string_view text, std::size_t& index) {
    bool leap = false;
    int monthValue = 0;
    return year(text, index, leap) && character(text, index, '-') && month(text, index, monthValue)
      && character(text, index, '-') && day(text, index, monthValue, leap);
  }

  bool
  duration(std::string_view text) {
    std::size_t index = 0;
    character(text, index, '-');
    if(!character(text, index, 'P')) {
      return false;
    }
    const auto component = [&text, &index](std::string_view designators, bool fraction, char& found) {
      const std::size_t start = index;
      while(index < text.size() && isDigit(text[index])) {
	++index;
      }
      if(index == start) {
	return false;
      }
      if(fraction && character(text, index, '.')) {
	const std::size_t decimals = index;
	while(index < text.size() && isDigit(text[index])) {
	  ++index;
	}
	if(index == decimals || index >= text.size() || text[index] != 'S') {
	  return false;
	}
      }
      if(index >= text.size() || designators.find(text[index]) == std::string_view::npos) {
	return false;
      }
      found = text[index++];
      return true;
    };
    bool any = false;
    std::string_view designators = "YMD";
    while(index < text.size() && text[index] != 'T') {
      char found = 0;
      if(!component(designators, false, found)) {
	return false;
      }
      designators = designators.substr(designators.find(found) + 1);
      any = true;
    }
    if(character(text, index, 'T')) {
      bool time = false;
      designators = "HMS";
      while(index < text.size()) {
	char found = 0;
	if(!component(designators, designators.find('S') != std::string_view::npos, found)) {
	  return false;
	}
	designators = designators.substr(designators.find(found) + 1);
	time = true;
      }
      if(!time) {
	return false;
      }
      any = true;
    }
    return any && index == text.size();
  }

  bool
  hexBinary(std::string_view text) {
    return text.size() % 2 == 0 && std::all_of(text.begin(), text.end(), [](char c) {
      return isDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    });
  }

  /*! Base64 octets count (std::nullopt when the value is invalid) */
  std::optional<std::size_t>
  base64Binary(std::string_view text) {
    std::string data;
    for(const char c : text) {
      if(c != ' ') {
	data += c;
      }
    }
    if(data.size() % 4 != 0) {
      return std::nullopt;
    }
    const auto valid = [](char c) { return isAlpha(c) || isDigit(c) || c == '+' || c == '/'; };
    std::size_t padding = 0;
    for(std::size_t i = 0 ; i < data.size() ; ++i) {
      if(data[i] == '=') {
	if(i + 2 < data.size()) {
	  return std::nullopt;
	}
	++padding;
      } else if(padding > 0 || !valid(data[i])) {
	return std::nullopt;
      }
    }
    if(padding == 2 && std::string_view("AQgw").find(data[data.size() - 3]) == std::string_view::npos) {
      return std::nullopt;
    }
    if(padding == 1 && std::string_view("AEIMQUYcgkosw048").find(data[data.size() - 2]) == std::string_view::npos) {
      return std::nullopt;
    }
    return data.size() / 4 * 3 - padding;
  }

  bool
  ncName(std::string_view text) {
    return !text.empty() && isNameStart(text.front())
      && std::all_of(text.begin() + 1, text.end(), [](char c) { return isNameChar(c); });
  }

  bool
  lexical(Lexical kind, std::string_view text) {
    switch(kind) {
    case Lexical::NONE:
    case Lexical::INTEGER:
      return true;
    case Lexical::NCNAME:
      return ncName(text);
    case Lexical::NAME:
      return !text.empty() && (isNameStart(text.front()) || text.front() == ':')
	&& std::all_of(text.begin() + 1, text.end(), [](char c) { return isNameChar(c) || c == ':'; });
    case Lexical::NMTOKEN:
      return !text.empty() && std::all_of(text.begin(), text.end(), [](char c) { return isNameChar(c) || c == ':'; });
    case Lexical::LANGUAGE: {
      std::size_t index = 0;
      bool first = true;
      while(true) {
	const std::size_t start = index;
	while(index < text.size() && (isAlpha(text[index]) || (!first && isDigit(text[index])))) {
	  ++index;
	}
	if(index == start || index - start > 8) {
	  return false;
	}
	if(index == text.size()) {
	  return true;
	}
	if(text[index++] != '-') {
	  return false;
	}
	first = false;
      }
    }
    }
    return false;
  }

  /*! Number of characters (code points) of an UTF-8 value */
  std::size_t
  codePoints(std::string_view text) noexcept {
    return static_cast<std::size_t>(std::count_if(text.begin(), text.end(), [](char c) {
      return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    }));
  }
  // Lexical forms -

}

const Builtin*
anch::xsd::detail::builtin(std::string_view name) noexcept {
  for(const Builtin& type : BUILTINS) {
    if(type.name == name) {
      return &type;
    }
  }
  return nullptr;
}

std::string
anch::xsd::detail::normalize(std::string_view value, WhiteSpace mode) {
  std::string res;
  res.reserve(value.size());
  if(mode == WhiteSpace::PRESERVE) {
    res = value;
  } else if(mode == WhiteSpace::REPLACE) {
    for(const char c : value) {
      res += isSpace(c) ? ' ' : c;
    }
  } else {
    bool space = false;
    for(const char c : value) {
      if(isSpace(c)) {
	space = !res.empty();
      } else {
	if(space) {
	  res += ' ';
	  space = false;
	}
	res += c;
      }
    }
  }
  return res;
}

std::optional<Decimal>
anch::xsd::detail::parseDecimal(std::string_view text, bool integer) {
  Decimal res;
  std::size_t index = 0;
  if(index < text.size() && (text[index] == '+' || text[index] == '-')) {
    res.negative = text[index] == '-';
    ++index;
  }
  std::size_t digits = 0;
  while(index < text.size() && isDigit(text[index])) {
    res.integer += text[index++];
    ++digits;
  }
  if(index < text.size() && text[index] == '.' && !integer) {
    ++index;
    while(index < text.size() && isDigit(text[index])) {
      res.fraction += text[index++];
      ++digits;
    }
  }
  if(digits == 0 || index != text.size()) {
    return std::nullopt;
  }
  res.integer.erase(0, std::min(res.integer.find_first_not_of('0'), res.integer.size()));
  res.fraction.erase(std::min(res.fraction.find_last_not_of('0') + 1, res.fraction.size()));
  if(res.integer.empty() && res.fraction.empty()) {
    res.negative = false;
  }
  return res;
}

int
anch::xsd::detail::compare(const Decimal& left, const Decimal& right) noexcept {
  if(left.negative != right.negative) {
    return left.negative ? -1 : 1;
  }
  int res = 0;
  if(left.integer.size() != right.integer.size()) {
    res = left.integer.size() < right.integer.size() ? -1 : 1;
  } else if(left.integer != right.integer) {
    res = left.integer < right.integer ? -1 : 1;
  } else if(left.fraction != right.fraction) {
    res = left.fraction < right.fraction ? -1 : 1;
  }
  return left.negative ? -res : res;
}

std::optional<double>
anch::xsd::detail::parseFloat(std::string_view text) {
  if(text == "INF" || text == "+INF") {
    return std::numeric_limits<double>::infinity();
  }
  if(text == "-INF") {
    return -std::numeric_limits<double>::infinity();
  }
  if(text == "NaN") {
    return std::numeric_limits<double>::quiet_NaN();
  }
  // (+|-)?([0-9]+(.[0-9]*)?|.[0-9]+)([Ee](+|-)?[0-9]+)?
  std::size_t index = 0;
  if(index < text.size() && (text[index] == '+' || text[index] == '-')) {
    ++index;
  }
  const std::size_t start = index;
  std::size_t digits = 0;
  while(index < text.size() && isDigit(text[index])) {
    ++index;
    ++digits;
  }
  if(index < text.size() && text[index] == '.') {
    ++index;
    while(index < text.size() && isDigit(text[index])) {
      ++index;
      ++digits;
    }
  }
  if(digits == 0) {
    return std::nullopt;
  }
  if(index < text.size() && (text[index] == 'e' || text[index] == 'E')) {
    ++index;
    if(index < text.size() && (text[index] == '+' || text[index] == '-')) {
      ++index;
    }
    std::size_t exponent = 0;
    while(index < text.size() && isDigit(text[index])) {
      ++index;
      ++exponent;
    }
    if(exponent == 0) {
      return std::nullopt;
    }
  }
  if(index != text.size()) {
    return std::nullopt;
  }
  std::string number(text.substr(start));
  if(number.front() == '.') {
    number.insert(0, "0");
  }
  double value = 0;
  const std::from_chars_result res = std::from_chars(number.data(), number.data() + number.size(), value);
  if(res.ec == std::errc::result_out_of_range) {
    value = std::numeric_limits<double>::infinity(); // XML Schema 1.1: out of range values are infinite
  }
  return (text.front() == '-') ? -value : value;
}

std::optional<std::string>
anch::xsd::detail::parseAtomic(const Simple& type, std::string_view value, Value& res) {
  const Builtin& builtin = *type.builtin;
  bool valid = true;
  res.length = codePoints(value);
  switch(builtin.primitive) {
  case Primitive::ANY:
  case Primitive::STRING:
  case Primitive::ANY_URI:
    valid = lexical(builtin.lexical, value);
    break;
  case Primitive::BOOLEAN:
    valid = value == "true" || value == "false" || value == "1" || value == "0";
    break;
  case Primitive::DECIMAL:
    res.decimal = parseDecimal(value, builtin.lexical == Lexical::INTEGER);
    valid = res.decimal.has_value();
    if(valid && !builtin.min.empty() && compare(*res.decimal, *parseDecimal(builtin.min, true)) < 0) {
      valid = false;
    }
    if(valid && !builtin.max.empty() && compare(*res.decimal, *parseDecimal(builtin.max, true)) > 0) {
      valid = false;
    }
    break;
  case Primitive::FLOAT:
    res.number = parseFloat(value);
    valid = res.number.has_value();
    break;
  case Primitive::DURATION:
    valid = duration(value);
    break;
  case Primitive::DATE_TIME: {
    std::size_t index = 0;
    valid = validDate(value, index) && character(value, index, 'T') && time(value, index) && timeZone(value, index);
    break;
  }
  case Primitive::TIME: {
    std::size_t index = 0;
    valid = time(value, index) && timeZone(value, index);
    break;
  }
  case Primitive::DATE: {
    std::size_t index = 0;
    valid = validDate(value, index) && timeZone(value, index);
    break;
  }
  case Primitive::G_YEAR_MONTH: {
    std::size_t index = 0;
    bool leap = false;
    int monthValue = 0;
    valid = year(value, index, leap) && character(value, index, '-') && month(value, index, monthValue)
      && timeZone(value, index);
    break;
  }
  case Primitive::G_YEAR: {
    std::size_t index = 0;
    bool leap = false;
    valid = year(value, index, leap) && timeZone(value, index);
    break;
  }
  case Primitive::G_MONTH_DAY: {
    std::size_t index = 0;
    int monthValue = 0;
    valid = character(value, index, '-') && character(value, index, '-') && month(value, index, monthValue)
      && character(value, index, '-') && day(value, index, monthValue, true) && timeZone(value, index);
    break;
  }
  case Primitive::G_DAY: {
    std::size_t index = 0;
    valid = character(value, index, '-') && character(value, index, '-') && character(value, index, '-')
      && day(value, index, 1, true) && timeZone(value, index);
    break;
  }
  case Primitive::G_MONTH: {
    std::size_t index = 0;
    int monthValue = 0;
    valid = character(value, index, '-') && character(value, index, '-') && month(value, index, monthValue)
      && timeZone(value, index);
    break;
  }
  case Primitive::HEX_BINARY:
    valid = hexBinary(value);
    res.length = value.size() / 2;
    break;
  case Primitive::BASE64_BINARY: {
    const std::optional<std::size_t> octets = base64Binary(value);
    valid = octets.has_value();
    res.length = octets.value_or(0);
    break;
  }
  case Primitive::QNAME: {
    const std::size_t colon = value.find(':');
    valid = (colon == std::string_view::npos) ? ncName(value)
      : ncName(value.substr(0, colon)) && ncName(value.substr(colon + 1));
    break;
  }
  }
  if(!valid) {
    return "'" + std::string(value) + "' is not a valid " + type.name;
  }
  return std::nullopt;
}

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
#include "xml/xsd/validator.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <deque>
#include <map>
#include <regex>
#include <set>
#include <sstream>

#include "val/constraints.hpp"
#include "xml/mappingError.hpp"
#include "xml/readerContext.hpp"

using anch::xml::ErrorCode;
using anch::xml::MappingError;
using anch::xml::ReaderContext;
using anch::xml::xsd::QName;
using anch::xml::xsd::SchemaError;
using anch::xml::xsd::SchemaSet;
using anch::xml::xsd::TypeRef;
using anch::xml::xsd::WhiteSpace;

namespace {

  const std::string XSI_URI = "http://www.w3.org/2001/XMLSchema-instance";
  const std::string XML_URI = "http://www.w3.org/XML/1998/namespace";

  // Built-in types +
  /*! Primitive type: lexical form, value comparison and facets */
  enum class Primitive {
    ANY,
    STRING,
    BOOLEAN,
    DECIMAL,
    FLOAT,
    DURATION,
    DATE_TIME,
    TIME,
    DATE,
    G_YEAR_MONTH,
    G_YEAR,
    G_MONTH_DAY,
    G_DAY,
    G_MONTH,
    HEX_BINARY,
    BASE64_BINARY,
    ANY_URI,
    QNAME
  };

  /*! Lexical constraint of a derived built-in type */
  enum class Lexical {
    NONE,
    INTEGER,
    LANGUAGE,
    NMTOKEN,
    NAME,
    NCNAME
  };

  /*! Built-in simple type */
  struct Builtin {
    std::string_view name;
    Primitive primitive;
    WhiteSpace whiteSpace;
    Lexical lexical = Lexical::NONE;
    std::string_view min = {};  // integer types bounds
    std::string_view max = {};
    std::string_view item = {}; // built-in list types
  };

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

  const Builtin*
  builtin(std::string_view name) noexcept {
    for(const Builtin& type : BUILTINS) {
      if(type.name == name) {
	return &type;
      }
    }
    return nullptr;
  }
  // Built-in types -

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

  std::string
  normalize(std::string_view value, WhiteSpace mode) {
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

  /*! Decimal value: sign, integer digits without leading zeros, fraction digits without trailing zeros */
  struct Decimal {
    bool negative = false;
    std::string integer;
    std::string fraction;
  };

  std::optional<Decimal>
  parseDecimal(std::string_view text, bool integer) {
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
  compare(const Decimal& left, const Decimal& right) noexcept {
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
  parseFloat(std::string_view text) {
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

  /*! Optional time zone: Z or (+|-)hh:mm, then the end of the value */
  bool
  timezone(std::string_view text, std::size_t& index) {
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

namespace anch::xml::xsd::detail {

  /*! Restriction step: facets */
  struct Step {
    std::optional<std::size_t> length;
    std::optional<std::size_t> minLength;
    std::optional<std::size_t> maxLength;
    std::optional<std::size_t> totalDigits;
    std::optional<std::size_t> fractionDigits;
    std::vector<std::pair<std::string, anch::val::Pattern>> patterns;
    std::vector<std::string> enumeration;
    std::optional<std::string> minInclusive;
    std::optional<std::string> maxInclusive;
    std::optional<std::string> minExclusive;
    std::optional<std::string> maxExclusive;
  };

  /*! Compiled simple type */
  struct Simple {
    std::string name;
    const Builtin* builtin = nullptr;
    WhiteSpace whiteSpace = WhiteSpace::PRESERVE;
    const Simple* item = nullptr;
    std::vector<Step> steps;
  };

  struct ElementDecl;

  /*! Compiled attribute */
  struct AttributeDecl {
    QName name;
    const Simple* type = nullptr;
    bool required = false;
    std::optional<std::string> defaultValue;
    std::optional<std::string> fixed;
  };

  /*! Compiled particle */
  struct Particle {
    const ElementDecl* element = nullptr;
    std::size_t minOccurs = 1;
    std::optional<std::size_t> maxOccurs = 1;
  };

  /*! Compiled complex type */
  struct Complex {
    bool any = false;
    bool simpleContent = false;
    const Simple* text = nullptr;
    std::vector<Particle> sequence;
    std::vector<AttributeDecl> attributes;
    bool compiled = false;
    bool compiling = false;
  };

  /*! Compiled element */
  struct ElementDecl {
    QName name;
    const Simple* simple = nullptr;
    const Complex* complex = nullptr;
    bool nillable = false;
    std::optional<std::string> defaultValue;
    std::optional<std::string> fixed;
  };

  /*! Compiled schemas */
  struct Compiled {
    std::deque<Simple> simples;
    std::deque<Complex> complexes;
    std::deque<ElementDecl> elements;
    std::map<QName, const Simple*> namedSimples;
    std::map<QName, Complex*> namedComplexes;
    std::map<QName, const ElementDecl*> globals;
    std::set<QName> compilingSimples;
    const Complex* anyType = nullptr;
  };

}  // anch::xml::xsd::detail

using anch::xml::xsd::detail::AttributeDecl;
using anch::xml::xsd::detail::Compiled;
using anch::xml::xsd::detail::Complex;
using anch::xml::xsd::detail::ElementDecl;
using anch::xml::xsd::detail::Particle;
using anch::xml::xsd::detail::Simple;
using anch::xml::xsd::detail::Step;

namespace {

  /*! Text of a qualified name */
  std::string
  text(const QName& name) {
    if(name.uri == anch::xml::xsd::XS_URI) {
      return "xs:" + name.local;
    }
    return name.uri.empty() ? name.local : "{" + name.uri + "}" + name.local;
  }

  // Values +
  /*! Lexical and value check of an atomic value (already normalized) */
  struct Value {
    std::optional<Decimal> decimal;
    std::optional<double> number;
    std::size_t length = 0;
  };

  /*! Parse an atomic value: error message or value */
  std::optional<std::string>
  parseAtomic(const Simple& type, std::string_view value, Value& res) {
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
      valid = validDate(value, index) && character(value, index, 'T') && time(value, index) && timezone(value, index);
      break;
    }
    case Primitive::TIME: {
      std::size_t index = 0;
      valid = time(value, index) && timezone(value, index);
      break;
    }
    case Primitive::DATE: {
      std::size_t index = 0;
      valid = validDate(value, index) && timezone(value, index);
      break;
    }
    case Primitive::G_YEAR_MONTH: {
      std::size_t index = 0;
      bool leap = false;
      int monthValue = 0;
      valid = year(value, index, leap) && character(value, index, '-') && month(value, index, monthValue)
	&& timezone(value, index);
      break;
    }
    case Primitive::G_YEAR: {
      std::size_t index = 0;
      bool leap = false;
      valid = year(value, index, leap) && timezone(value, index);
      break;
    }
    case Primitive::G_MONTH_DAY: {
      std::size_t index = 0;
      int monthValue = 0;
      valid = character(value, index, '-') && character(value, index, '-') && month(value, index, monthValue)
	&& character(value, index, '-') && day(value, index, monthValue, true) && timezone(value, index);
      break;
    }
    case Primitive::G_DAY: {
      std::size_t index = 0;
      valid = character(value, index, '-') && character(value, index, '-') && character(value, index, '-')
	&& day(value, index, 1, true) && timezone(value, index);
      break;
    }
    case Primitive::G_MONTH: {
      std::size_t index = 0;
      int monthValue = 0;
      valid = character(value, index, '-') && character(value, index, '-') && month(value, index, monthValue)
	&& timezone(value, index);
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

  /*! Equality of two values of a type */
  bool
  equals(const Simple& type, std::string_view value, const Value& parsed, std::string_view other) {
    if(type.item != nullptr) {
      return value == other;
    }
    switch(type.builtin->primitive) {
    case Primitive::DECIMAL: {
      const std::optional<Decimal> decimal = parseDecimal(other, false);
      return decimal && parsed.decimal && compare(*parsed.decimal, *decimal) == 0;
    }
    case Primitive::FLOAT: {
      const std::optional<double> number = parseFloat(other);
      return number && parsed.number
	&& (*number == *parsed.number || (std::isnan(*number) && std::isnan(*parsed.number)));
    }
    case Primitive::BOOLEAN:
      return (value == "true" || value == "1") == (other == "true" || other == "1");
    default:
      return value == other;
    }
  }

  /*! Comparison with a bound: < 0, 0, > 0, std::nullopt when the values are not comparable (NaN) */
  std::optional<int>
  compareBound(const Simple& type, const Value& parsed, std::string_view bound) {
    if(type.builtin->primitive == Primitive::DECIMAL) {
      return compare(*parsed.decimal, *parseDecimal(bound, false));
    }
    const double value = *parsed.number;
    const double other = *parseFloat(bound);
    if(std::isnan(value) || std::isnan(other)) {
      return std::nullopt;
    }
    return (value < other) ? -1 : (value > other ? 1 : 0);
  }

  /*! Check the facets of a step: error message */
  std::optional<std::string>
  checkStep(const Simple& type, const Step& step, std::string_view value, const Value& parsed, std::size_t length) {
    if(step.length && length != *step.length) {
      return "length " + std::to_string(length) + " is not " + std::to_string(*step.length);
    }
    if(step.minLength && length < *step.minLength) {
      return "length " + std::to_string(length) + " is lower than minLength " + std::to_string(*step.minLength);
    }
    if(step.maxLength && length > *step.maxLength) {
      return "length " + std::to_string(length) + " is greater than maxLength " + std::to_string(*step.maxLength);
    }
    if(!step.patterns.empty() && std::none_of(step.patterns.begin(), step.patterns.end(), [value](const auto& pattern) {
      return (*pattern.second.matcher)(value);
    })) {
      return "'" + std::string(value) + "' does not match pattern '" + step.patterns.front().first + "'";
    }
    if(!step.enumeration.empty() && std::none_of(step.enumeration.begin(), step.enumeration.end(),
						 [&type, value, &parsed](const std::string& allowed) {
						   return equals(type, value, parsed, allowed);
						 })) {
      return "'" + std::string(value) + "' is not an enumerated value";
    }
    const auto bound = [&type, &parsed, &value](const std::optional<std::string>& facet, std::string_view name,
						auto accept) -> std::optional<std::string> {
      if(!facet) {
	return std::nullopt;
      }
      const std::optional<int> res = compareBound(type, parsed, *facet);
      if(!res || !accept(*res)) {
	return "'" + std::string(value) + "' does not respect " + std::string(name) + " " + *facet;
      }
      return std::nullopt;
    };
    if(auto error = bound(step.minInclusive, "minInclusive", [](int res) { return res >= 0; }) ; error) {
      return error;
    }
    if(auto error = bound(step.minExclusive, "minExclusive", [](int res) { return res > 0; }) ; error) {
      return error;
    }
    if(auto error = bound(step.maxInclusive, "maxInclusive", [](int res) { return res <= 0; }) ; error) {
      return error;
    }
    if(auto error = bound(step.maxExclusive, "maxExclusive", [](int res) { return res < 0; }) ; error) {
      return error;
    }
    if(step.totalDigits && parsed.decimal
       && std::max<std::size_t>(1, parsed.decimal->integer.size() + parsed.decimal->fraction.size()) > *step.totalDigits) {
      return "'" + std::string(value) + "' has more than " + std::to_string(*step.totalDigits) + " digits";
    }
    if(step.fractionDigits && parsed.decimal && parsed.decimal->fraction.size() > *step.fractionDigits) {
      return "'" + std::string(value) + "' has more than " + std::to_string(*step.fractionDigits) + " fraction digits";
    }
    return std::nullopt;
  }

  /*! Check a value: error code and message */
  std::optional<std::pair<ErrorCode, std::string>>
  checkValue(const Simple& type, std::string_view raw) {
    const std::string value = normalize(raw, type.whiteSpace);
    Value parsed;
    std::size_t length = 0;
    if(type.item != nullptr) {
      std::size_t start = 0;
      while(start < value.size()) {
	std::size_t end = value.find(' ', start);
	if(end == std::string::npos) {
	  end = value.size();
	}
	if(auto error = checkValue(*type.item, std::string_view(value).substr(start, end - start)) ; error) {
	  return error;
	}
	++length;
	start = end + 1;
      }
    } else {
      if(std::optional<std::string> error = parseAtomic(type, value, parsed) ; error) {
	return std::make_pair(ErrorCode::INVALID_FORMAT, *error);
      }
      length = parsed.length;
    }
    for(const Step& step : type.steps) {
      if(std::optional<std::string> error = checkStep(type, step, value, parsed, length) ; error) {
	return std::make_pair(ErrorCode::CONSTRAINT_VIOLATION, *error);
      }
    }
    return std::nullopt;
  }
  // Values -

  // Compilation +
  class Compiler {
  private:
    const SchemaSet& _schemas;
    Compiled& _compiled;

  public:
    Compiler(const SchemaSet& schemas, Compiled& compiled): _schemas(schemas), _compiled(compiled) {
      Complex& any = _compiled.complexes.emplace_back();
      any.any = true;
      any.compiled = true;
      _compiled.anyType = &any;
    }

    void
    compile() {
      for(const auto& [uri, schema] : _schemas.schemas()) {
	for(const anch::xml::xsd::Element& element : schema.elements) {
	  global(QName{uri, element.name});
	}
	for(const anch::xml::xsd::ComplexType& type : schema.complexTypes) {
	  complexNamed(QName{uri, type.name});
	}
	for(const anch::xml::xsd::SimpleType& type : schema.simpleTypes) {
	  simpleNamed(QName{uri, type.name});
	}
      }
    }

  private:
    [[noreturn]] static void
    fail(const std::string& path, const std::string& message) {
      throw SchemaError(path, message);
    }

    // Simple types +
    const Simple*
    simpleNamed(const QName& name) {
      auto iter = _compiled.namedSimples.find(name);
      if(iter != _compiled.namedSimples.end()) {
	return iter->second;
      }
      if(name.uri == anch::xml::xsd::XS_URI) {
	const Builtin* type = builtin(name.local);
	if(type == nullptr) {
	  return nullptr;
	}
	Simple& res = _compiled.simples.emplace_back();
	res.name = text(name);
	if(!type->item.empty()) {
	  res.item = simpleNamed(QName{name.uri, std::string(type->item)});
	  res.whiteSpace = WhiteSpace::COLLAPSE;
	  res.steps.emplace_back().minLength = 1;
	} else {
	  res.builtin = type;
	  res.whiteSpace = type->whiteSpace;
	}
	_compiled.namedSimples.emplace(name, &res);
	return &res;
      }
      const anch::xml::xsd::SimpleType* type = _schemas.simpleType(name);
      if(type == nullptr) {
	return nullptr;
      }
      if(!_compiled.compilingSimples.insert(name).second) {
	fail(text(name), "simple type derives from itself");
      }
      const Simple* res = simple(*type, text(name));
      _compiled.compilingSimples.erase(name);
      _compiled.namedSimples.emplace(name, res);
      return res;
    }

    const Simple*
    simpleRef(const TypeRef& ref, const std::string& path) {
      if(ref.simple) {
	return simple(*ref.simple, path);
      }
      if(ref.complex) {
	fail(path, "a simple type is expected");
      }
      if(ref.name.empty()) {
	return simpleNamed(QName{std::string(anch::xml::xsd::XS_URI), "anySimpleType"});
      }
      const Simple* res = simpleNamed(ref.name);
      if(res == nullptr) {
	fail(path, "simple type " + text(ref.name) + " is not found");
      }
      return res;
    }

    const Simple*
    simple(const anch::xml::xsd::SimpleType& type, const std::string& path) {
      const std::string name = type.name.empty() ? path : type.name;
      const Simple* base = simpleRef(type.base, path);
      Simple res;
      if(type.list) {
	if(base->item != nullptr) {
	  fail(path, "list of a list type");
	}
	res.item = base;
	res.whiteSpace = WhiteSpace::COLLAPSE;
      } else {
	res = *base;
      }
      res.name = name;
      const anch::xml::xsd::Facets& facets = type.facets;
      if(!facets.empty()) {
	Step step;
	const bool list = res.item != nullptr;
	const Primitive primitive = list ? Primitive::STRING : res.builtin->primitive;
	const bool lengths = list || primitive == Primitive::STRING || primitive == Primitive::ANY_URI
	  || primitive == Primitive::HEX_BINARY || primitive == Primitive::BASE64_BINARY || primitive == Primitive::QNAME
	  || primitive == Primitive::ANY;
	const bool numeric = !list && (primitive == Primitive::DECIMAL || primitive == Primitive::FLOAT);
	const bool bounds = facets.minInclusive || facets.maxInclusive || facets.minExclusive || facets.maxExclusive;
	if((facets.length || facets.minLength || facets.maxLength) && !lengths) {
	  fail(path, "length facets do not apply to " + name);
	}
	if((facets.totalDigits || facets.fractionDigits) && (list || primitive != Primitive::DECIMAL)) {
	  fail(path, "digits facets do not apply to " + name);
	}
	if(bounds && !numeric) {
	  fail(path, "bounds facets of " + name + " are not supported (numeric types only)");
	}
	step.length = facets.length;
	step.minLength = facets.minLength;
	step.maxLength = facets.maxLength;
	step.totalDigits = facets.totalDigits;
	step.fractionDigits = facets.fractionDigits;
	for(const std::string& pattern : facets.patterns) {
	  try {
	    step.patterns.emplace_back(pattern, anch::val::xsdPattern(pattern));
	  } catch(const std::invalid_argument& error) {
	    fail(path, error.what());
	  } catch(const std::regex_error& error) {
	    fail(path, "invalid pattern '" + pattern + "': " + error.what());
	  }
	}
	if(facets.whiteSpace) {
	  res.whiteSpace = *facets.whiteSpace;
	}
	for(const std::string& value : facets.enumeration) {
	  step.enumeration.push_back(normalize(value, res.whiteSpace));
	}
	const auto bound = [&path, primitive](const std::optional<std::string>& facet) {
	  if(!facet) {
	    return facet;
	  }
	  const std::string value = normalize(*facet, WhiteSpace::COLLAPSE);
	  const bool valid = (primitive == Primitive::DECIMAL) ? parseDecimal(value, false).has_value()
	    : parseFloat(value).has_value();
	  if(!valid) {
	    fail(path, "invalid bound '" + *facet + "'");
	  }
	  return std::optional<std::string>(value);
	};
	step.minInclusive = bound(facets.minInclusive);
	step.maxInclusive = bound(facets.maxInclusive);
	step.minExclusive = bound(facets.minExclusive);
	step.maxExclusive = bound(facets.maxExclusive);
	res.steps.push_back(std::move(step));
      }
      return &_compiled.simples.emplace_back(std::move(res));
    }
    // Simple types -

    // Complex types +
    /*! Named complex type (derivation: base of an extension, which has to be compiled) */
    Complex*
    complexNamed(const QName& name, bool derivation = false) {
      auto iter = _compiled.namedComplexes.find(name);
      if(iter != _compiled.namedComplexes.end()) {
	if(derivation && iter->second->compiling) {
	  fail(text(name), "complex type derives from itself");
	}
	return iter->second;
      }
      if(name.uri == anch::xml::xsd::XS_URI && name.local == "anyType") {
	return const_cast<Complex*>(_compiled.anyType);
      }
      const anch::xml::xsd::ComplexType* type = _schemas.complexType(name);
      if(type == nullptr) {
	return nullptr;
      }
      Complex& res = _compiled.complexes.emplace_back();
      _compiled.namedComplexes.emplace(name, &res);
      complex(*type, name.uri, text(name), res);
      return &res;
    }

    void
    complex(const anch::xml::xsd::ComplexType& type, const std::string& target, const std::string& path, Complex& res) {
      res.compiling = true;
      if(type.simpleContent) {
	res.simpleContent = true;
	if(const Complex* base = complexNamed(type.base, true) ; base != nullptr) {
	  if(!base->simpleContent) {
	    fail(path, "simple content extension of " + text(type.base) + " which has no simple content");
	  }
	  res.text = base->text;
	  res.attributes = base->attributes;
	} else {
	  res.text = simpleRef(TypeRef{type.base, {}, {}}, path);
	}
      } else if(!type.base.empty()) {
	const Complex* base = complexNamed(type.base, true);
	if(base == nullptr) {
	  fail(path, "complex type " + text(type.base) + " is not found");
	}
	if(base->simpleContent || base->any) {
	  fail(path, "complex content extension of " + text(type.base) + " is not supported");
	}
	res.sequence = base->sequence;
	res.attributes = base->attributes;
      }
      for(const anch::xml::xsd::Element& element : type.sequence) {
	res.sequence.push_back(particle(element, target, path));
      }
      for(const anch::xml::xsd::Attribute& attribute : type.attributes) {
	AttributeDecl decl = this->attribute(attribute, target, path);
	if(std::any_of(res.attributes.begin(), res.attributes.end(),
		       [&decl](const AttributeDecl& other) { return other.name == decl.name; })) {
	  fail(path, "attribute " + text(decl.name) + " is declared twice");
	}
	res.attributes.push_back(std::move(decl));
      }
      res.compiling = false;
      res.compiled = true;
    }

    AttributeDecl
    attribute(const anch::xml::xsd::Attribute& attribute, const std::string& target, const std::string& path) {
      AttributeDecl res;
      const anch::xml::xsd::Attribute* declaration = &attribute;
      if(!attribute.ref.empty()) {
	declaration = _schemas.attribute(attribute.ref);
	if(declaration == nullptr) {
	  fail(path, "attribute " + text(attribute.ref) + " is not found");
	}
	res.name = attribute.ref;
      } else {
	res.name = QName{attribute.qualified ? target : std::string(), attribute.name};
      }
      res.required = attribute.required;
      res.type = simpleRef(declaration->type, path + "/@" + res.name.local);
      res.defaultValue = attribute.defaultValue ? attribute.defaultValue : declaration->defaultValue;
      res.fixed = attribute.fixed ? attribute.fixed : declaration->fixed;
      checkValues(res.type, res.defaultValue, res.fixed, path + "/@" + res.name.local);
      return res;
    }

    void
    checkValues(const Simple* type, const std::optional<std::string>& defaultValue,
		const std::optional<std::string>& fixed, const std::string& path) {
      for(const std::optional<std::string>& value : {defaultValue, fixed}) {
	if(value && type != nullptr) {
	  if(auto error = checkValue(*type, *value) ; error) {
	    fail(path, "invalid value constraint: " + error->second);
	  }
	}
      }
    }

    Particle
    particle(const anch::xml::xsd::Element& element, const std::string& target, const std::string& path) {
      Particle res;
      res.minOccurs = element.minOccurs;
      res.maxOccurs = element.maxOccurs;
      if(!element.ref.empty()) {
	res.element = global(element.ref);
	if(res.element == nullptr) {
	  fail(path, "element " + text(element.ref) + " is not found");
	}
      } else {
	ElementDecl& decl = _compiled.elements.emplace_back();
	decl.name = QName{element.qualified ? target : std::string(), element.name};
	declare(decl, element, target, path + "/" + element.name);
	res.element = &decl;
      }
      return res;
    }

    const ElementDecl*
    global(const QName& name) {
      auto iter = _compiled.globals.find(name);
      if(iter != _compiled.globals.end()) {
	return iter->second;
      }
      const anch::xml::xsd::Element* element = _schemas.element(name);
      if(element == nullptr) {
	return nullptr;
      }
      ElementDecl& decl = _compiled.elements.emplace_back();
      decl.name = name;
      _compiled.globals.emplace(name, &decl);
      declare(decl, *element, name.uri, text(name));
      return &decl;
    }

    void
    declare(ElementDecl& decl, const anch::xml::xsd::Element& element, const std::string& target,
	    const std::string& path) {
      decl.nillable = element.nillable;
      decl.defaultValue = element.defaultValue;
      decl.fixed = element.fixed;
      if(element.type.complex) {
	Complex& type = _compiled.complexes.emplace_back();
	complex(*element.type.complex, target, path, type);
	decl.complex = &type;
      } else if(element.type.simple) {
	decl.simple = simple(*element.type.simple, path);
      } else if(element.type.name.empty()) {
	decl.complex = _compiled.anyType;
      } else if(const Complex* type = complexNamed(element.type.name) ; type != nullptr) {
	decl.complex = type;
      } else {
	decl.simple = simpleRef(element.type, path);
      }
      const Simple* text = (decl.simple != nullptr) ? decl.simple
	: (decl.complex->simpleContent ? decl.complex->text : nullptr);
      if((decl.defaultValue || decl.fixed) && text == nullptr) {
	fail(path, "value constraint of an element without simple content");
      }
      checkValues(text, decl.defaultValue, decl.fixed, path);
    }
    // Complex types -
  };
  // Compilation -

  // Validation +
  class Validation {
  private:
    const Compiled& _compiled;
    ReaderContext& _reader;

  public:
    Validation(const Compiled& compiled, ReaderContext& reader): _compiled(compiled), _reader(reader) {
      // Nothing to do
    }

    void
    document() {
      while(_reader.next() != anch::xml::EventType::START_ELEMENT) {
	// Prolog: processing instructions
      }
      const QName name{std::string(_reader.name().uri), std::string(_reader.name().local)};
      auto iter = _compiled.globals.find(name);
      if(iter == _compiled.globals.end()) {
	_reader.fail(ErrorCode::UNEXPECTED_FIELD, "element " + text(name) + " is not declared");
      }
      try {
	element(*iter->second);
      } catch(MappingError& error) {
	error.prependField(name.local);
	throw;
      }
      while(_reader.next() != anch::xml::EventType::END_DOCUMENT) {
	// Epilog: processing instructions
      }
    }

  private:
    [[noreturn]] void
    fail(ErrorCode code, const std::string& message, std::string_view field = {}) {
      try {
	_reader.fail(code, message);
      } catch(MappingError& error) {
	if(!field.empty()) {
	  error.prependField(field);
	}
	throw;
      }
    }

    void
    value(const anch::xml::xsd::detail::Simple& type, std::string_view value, std::string_view field = {}) {
      if(auto error = checkValue(type, value) ; error) {
	fail(error->first, error->second, field);
      }
    }

    void
    fixed(const anch::xml::xsd::detail::Simple& type, std::string_view value, const std::string& fixedValue,
	  std::string_view field = {}) {
      const std::string normalized = normalize(value, type.whiteSpace);
      Value parsed;
      if(type.item == nullptr) {
	parseAtomic(type, normalized, parsed);
      }
      if(!equals(type, normalized, parsed, normalize(fixedValue, type.whiteSpace))) {
	fail(ErrorCode::CONSTRAINT_VIOLATION, "value is not the fixed one '" + fixedValue + "'", field);
      }
    }

    /*! Validate the attributes: \c xsi:nil value */
    bool
    attributes(const ElementDecl& decl, const Complex* type) {
      bool nil = false;
      std::vector<bool> found(type == nullptr ? 0 : type->attributes.size(), false);
      for(const anch::xml::Attribute& attribute : _reader.attributes()) {
	const std::string field = "@" + std::string(attribute.name.local);
	if(attribute.name.uri == XSI_URI) {
	  const std::string_view local = attribute.name.local;
	  if(local == "nil") {
	    const std::string value = normalize(attribute.value, WhiteSpace::COLLAPSE);
	    if(value != "true" && value != "false" && value != "1" && value != "0") {
	      fail(ErrorCode::INVALID_FORMAT, "xsi:nil is not a boolean", field);
	    }
	    if(!decl.nillable) {
	      fail(ErrorCode::UNEXPECTED_FIELD, "element is not nillable", field);
	    }
	    nil = value == "true" || value == "1";
	  } else if(local == "type") {
	    fail(ErrorCode::UNEXPECTED_FIELD, "xsi:type is not supported", field);
	  } else if(local != "schemaLocation" && local != "noNamespaceSchemaLocation") {
	    fail(ErrorCode::UNEXPECTED_FIELD, "attribute xsi:" + std::string(local) + " is not declared", field);
	  }
	  continue;
	}
	if(attribute.name.uri == XML_URI || (type != nullptr && type->any)) {
	  continue;
	}
	std::size_t index = 0;
	while(type != nullptr && index < type->attributes.size()
	      && (type->attributes[index].name.uri != attribute.name.uri
		  || type->attributes[index].name.local != attribute.name.local)) {
	  ++index;
	}
	if(type == nullptr || index == type->attributes.size()) {
	  fail(ErrorCode::UNEXPECTED_FIELD, "attribute '" + std::string(attribute.name.local) + "' is not declared",
	       field);
	}
	const AttributeDecl& declaration = type->attributes[index];
	found[index] = true;
	this->value(*declaration.type, attribute.value, field);
	if(declaration.fixed) {
	  fixed(*declaration.type, attribute.value, *declaration.fixed, field);
	}
      }
      for(std::size_t index = 0 ; index < found.size() ; ++index) {
	if(type->attributes[index].required && !found[index]) {
	  fail(ErrorCode::MISSING_FIELD, "required attribute is missing", "@" + type->attributes[index].name.local);
	}
      }
      return nil;
    }

    /*! Text content (no child element) */
    std::string
    content() {
      std::string res;
      while(true) {
	switch(_reader.next()) {
	case anch::xml::EventType::TEXT:
	  res += _reader.text();
	  break;
	case anch::xml::EventType::START_ELEMENT:
	  fail(ErrorCode::UNEXPECTED_FIELD, "unexpected element '" + std::string(_reader.name().local)
	       + "' in a simple content");
	case anch::xml::EventType::END_ELEMENT:
	  return res;
	default:
	  break;
	}
      }
    }

    void
    simpleContent(const ElementDecl& decl, const anch::xml::xsd::detail::Simple& type) {
      std::string content = this->content();
      if(content.empty() && (decl.fixed || decl.defaultValue)) {
	content = decl.fixed ? *decl.fixed : *decl.defaultValue;
      }
      value(type, content);
      if(decl.fixed) {
	fixed(type, content, *decl.fixed);
      }
    }

    void
    element(const ElementDecl& decl) {
      const bool nil = attributes(decl, decl.complex);
      if(nil) {
	if(decl.fixed) {
	  fail(ErrorCode::CONSTRAINT_VIOLATION, "a nil element has no fixed value");
	}
	while(true) {
	  const anch::xml::EventType event = _reader.next();
	  if(event == anch::xml::EventType::END_ELEMENT) {
	    return;
	  }
	  if(event == anch::xml::EventType::TEXT || event == anch::xml::EventType::START_ELEMENT) {
	    fail(ErrorCode::INVALID_FORMAT, "a nil element has no content");
	  }
	}
      }
      if(decl.simple != nullptr) {
	simpleContent(decl, *decl.simple);
	return;
      }
      const Complex& type = *decl.complex;
      if(type.any) {
	_reader.skip();
	return;
      }
      if(type.simpleContent) {
	try {
	  simpleContent(decl, *type.text);
	} catch(MappingError& error) {
	  if(error.getPath().empty()) {
	    error.prependField("text()"); // as the objects mapping
	  }
	  throw;
	}
	return;
      }
      sequence(type);
    }

    void
    missing(const Particle& particle) {
      fail(ErrorCode::MISSING_FIELD, "required element is missing", particle.element->name.local);
    }

    void
    sequence(const Complex& type) {
      std::size_t index = 0;
      std::size_t count = 0;
      while(true) {
	const anch::xml::EventType event = _reader.next();
	if(event == anch::xml::EventType::END_ELEMENT) {
	  break;
	}
	if(event == anch::xml::EventType::TEXT) {
	  if(type.sequence.empty() || !_reader.whitespace()) {
	    fail(ErrorCode::INVALID_FORMAT, type.sequence.empty() ? "an empty element has no content" : "unexpected text");
	  }
	  continue;
	}
	if(event != anch::xml::EventType::START_ELEMENT) {
	  continue;
	}
	const std::string_view uri = _reader.name().uri;
	const std::string_view local = _reader.name().local;
	while(index < type.sequence.size()) {
	  const Particle& particle = type.sequence[index];
	  if(particle.element->name.uri == uri && particle.element->name.local == local
	     && (!particle.maxOccurs || count < *particle.maxOccurs)) {
	    break;
	  }
	  if(count < particle.minOccurs) {
	    if(particle.element->name.uri == uri && particle.element->name.local == local) {
	      break; // maxOccurs reached: unexpected element below
	    }
	    missing(particle);
	  }
	  ++index;
	  count = 0;
	}
	if(index == type.sequence.size() || (type.sequence[index].maxOccurs && count >= *type.sequence[index].maxOccurs)) {
	  fail(ErrorCode::UNEXPECTED_FIELD, "element '" + std::string(local) + "' is not expected");
	}
	const Particle& particle = type.sequence[index];
	++count;
	const std::string name(local);
	try {
	  element(*particle.element);
	} catch(MappingError& error) {
	  if(!particle.maxOccurs || *particle.maxOccurs > 1) {
	    error.prependIndex(count);
	  }
	  error.prependField(name);
	  throw;
	}
      }
      for( ; index < type.sequence.size() ; ++index, count = 0) {
	if(count < type.sequence[index].minOccurs) {
	  missing(type.sequence[index]);
	}
      }
    }
  };
  // Validation -

}

anch::xml::xsd::Validator::Validator(const SchemaSet& schemas) {
  auto compiled = std::make_shared<Compiled>();
  Compiler(schemas, *compiled).compile();
  _compiled = std::move(compiled);
}

void
anch::xml::xsd::Validator::validate(std::istream& input, const anch::xml::MappingOptions& options) const {
  anch::xml::MappingOptions readOptions = options;
  readOptions.read_comments = false;
  ReaderContext reader(input, readOptions);
  Validation(*_compiled, reader).document();
}

void
anch::xml::xsd::Validator::validate(std::string_view document, const anch::xml::MappingOptions& options) const {
  std::istringstream input{std::string(document)};
  validate(input, options);
}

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
#include "xsd/detail/models.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <format>
#include <limits>

#include "xsd/generator.hpp"

using anch::xsd::GeneratorError;
using anch::xsd::QName;
using anch::xsd::SchemaSet;
using anch::xsd::TypeRef;
using anch::xsd::WhiteSpace;
using anch::xsd::detail::models::Category;
using anch::xsd::detail::models::Enumeration;
using anch::xsd::detail::models::Field;
using anch::xsd::detail::models::Generator;
using anch::xsd::detail::models::Kind;
using anch::xsd::detail::models::Model;
using anch::xsd::detail::models::Scalar;
using anch::xsd::detail::models::Shape;
using anch::xsd::detail::models::Unsupported;

using anch::xsd::detail::models::Builtin;

namespace {

  // C++ names, literals and comments (anch-codegen) +
  using anch::codegen::isDigit;
  using anch::codegen::trim;
  // C++ names, literals and comments (anch-codegen) -

  // Built-in types +
  const Builtin BUILTINS[] = {
    {"anySimpleType", "std::string", Category::STRING, false},
    {"string", "std::string", Category::STRING, false},
    {"normalizedString", "std::string", Category::STRING, false},
    {"token", "std::string", Category::STRING, true},
    {"language", "std::string", Category::STRING, true},
    {"NMTOKEN", "std::string", Category::STRING, true},
    {"Name", "std::string", Category::STRING, true},
    {"NCName", "std::string", Category::STRING, true},
    {"ID", "std::string", Category::STRING, true},
    {"IDREF", "std::string", Category::STRING, true},
    {"ENTITY", "std::string", Category::STRING, true},
    {"anyURI", "std::string", Category::STRING, true},
    {"QName", "std::string", Category::TEXT, true},
    {"NOTATION", "std::string", Category::TEXT, true},
    {"duration", "std::string", Category::TEXT, true},
    {"gYearMonth", "std::string", Category::TEXT, true},
    {"gYear", "std::string", Category::TEXT, true},
    {"gMonthDay", "std::string", Category::TEXT, true},
    {"gDay", "std::string", Category::TEXT, true},
    {"gMonth", "std::string", Category::TEXT, true},
    {"hexBinary", "std::string", Category::TEXT, true},
    {"base64Binary", "std::string", Category::TEXT, true},
    {"boolean", "bool", Category::BOOLEAN, true},
    {"float", "float", Category::FLOAT, true},
    {"double", "double", Category::FLOAT, true},
    {"decimal", "double", Category::FLOAT, true},
    {"integer", "int64_t", Category::INTEGER, true},
    {"long", "int64_t", Category::INTEGER, true},
    {"int", "int32_t", Category::INTEGER, true},
    {"short", "int16_t", Category::INTEGER, true},
    {"byte", "int8_t", Category::INTEGER, true},
    {"nonPositiveInteger", "int64_t", Category::INTEGER, true, {}, "0"},
    {"negativeInteger", "int64_t", Category::INTEGER, true, {}, "-1"},
    {"nonNegativeInteger", "uint64_t", Category::INTEGER, true},
    {"positiveInteger", "uint64_t", Category::INTEGER, true, "1", {}},
    {"unsignedLong", "uint64_t", Category::INTEGER, true},
    {"unsignedInt", "uint32_t", Category::INTEGER, true},
    {"unsignedShort", "uint16_t", Category::INTEGER, true},
    {"unsignedByte", "uint8_t", Category::INTEGER, true},
    {"dateTime", "anch::date::DateTime", Category::DATE, true},
    {"date", "anch::date::Date", Category::DATE, true},
    {"time", "anch::date::OffsetTime", Category::DATE, true}
  };

  const Builtin*
  builtin(std::string_view name) {
    for(const Builtin& type : BUILTINS) {
      if(type.name == name) {
	return &type;
      }
    }
    return nullptr;
  }

  /*! Integer literal of a C++ integer type (std::nullopt when the value is not an integer of the type) */
  std::optional<std::string>
  integerLiteral(const std::string& text, const std::string& cpp) {
    std::string value = trim(text);
    if(!value.empty() && value.front() == '+') {
      value.erase(0, 1);
    }
    const bool negative = !value.empty() && value.front() == '-';
    std::string digits = negative ? value.substr(1) : value;
    if(const std::size_t dot = digits.find('.') ; dot != std::string::npos) { // decimal value of an integer: 1.0
      if(digits.find_first_not_of('0', dot + 1) != std::string::npos) {
	return std::nullopt;
      }
      digits.erase(dot);
    }
    digits.erase(0, std::min(digits.find_first_not_of('0'), digits.size() - (digits.empty() ? 0 : 1)));
    if(digits.empty() || !std::all_of(digits.begin(), digits.end(), isDigit)) {
      return std::nullopt;
    }
    const std::string number = (negative && digits != "0") ? "-" + digits : digits;
    const char* end = number.data() + number.size();
    if(cpp.starts_with("uint")) {
      uint64_t parsed = 0;
      if(negative && digits != "0") {
	return std::nullopt;
      }
      if(std::from_chars(number.data(), end, parsed).ec != std::errc()) {
	return std::nullopt;
      }
      const uint64_t max = (cpp == "uint8_t") ? UINT8_MAX : (cpp == "uint16_t") ? UINT16_MAX
	: (cpp == "uint32_t") ? UINT32_MAX : UINT64_MAX;
      if(parsed > max) {
	return std::nullopt;
      }
      return number + (parsed > static_cast<uint64_t>(INT64_MAX) ? "u" : "");
    }
    int64_t parsed = 0;
    if(std::from_chars(number.data(), end, parsed).ec != std::errc()) {
      return std::nullopt;
    }
    const int64_t min = (cpp == "int8_t") ? INT8_MIN : (cpp == "int16_t") ? INT16_MIN
      : (cpp == "int32_t") ? INT32_MIN : INT64_MIN;
    const int64_t max = (cpp == "int8_t") ? INT8_MAX : (cpp == "int16_t") ? INT16_MAX
      : (cpp == "int32_t") ? INT32_MAX : INT64_MAX;
    if(parsed < min || parsed > max) {
      return std::nullopt;
    }
    if(parsed == INT64_MIN) {
      return "(-9223372036854775807 - 1)";
    }
    return number;
  }

  /*! Floating point literal (std::nullopt for infinites, NaN and invalid values) */
  std::optional<std::string>
  floatLiteral(const std::string& text) {
    std::string value = trim(text);
    if(!value.empty() && value.front() == '+') {
      value.erase(0, 1);
    }
    const bool negative = !value.empty() && value.front() == '-';
    if(negative) {
      value.erase(0, 1);
    }
    if(!value.empty() && value.front() == '.') {
      value.insert(0, "0");
    }
    if(value.empty() || !isDigit(value.front())) {
      return std::nullopt;
    }
    double parsed = 0;
    const char* end = value.data() + value.size();
    const std::from_chars_result res = std::from_chars(value.data(), end, parsed);
    if(res.ec != std::errc() || res.ptr != end || !std::isfinite(parsed)) {
      return std::nullopt;
    }
    return std::format("{}", negative ? -parsed : parsed);
  }
  // Built-in types -

}

Generator::Chain
Generator::chainOf(const TypeRef& ref) {
  Chain chain;
  TypeRef current = ref;
  for(std::size_t depth = 0 ; ; ++depth) {
    if(depth > 64) {
      throw GeneratorError("simple type " + ref.name.local + " derives from itself");
    }
    if(current.simple) {
      chain.steps.emplace_back(QName{}, current.simple.get());
      chain.list = chain.list || current.simple->list;
      TypeRef base = current.simple->base;
      current = base;
      continue;
    }
    if(current.complex) {
      throw Unsupported{"complex type used as a simple type"};
    }
    if(current.name.empty()) {
      chain.builtin = builtin("anySimpleType");
      return chain;
    }
    if(current.name.uri == anch::xsd::XS_URI) {
      if(current.name.local == "anyType") {
	throw Unsupported{"xs:anyType is not supported"};
      }
      chain.builtin = builtin(current.name.local);
      if(chain.builtin == nullptr) {
	if(current.name.local == "NMTOKENS" || current.name.local == "IDREFS" || current.name.local == "ENTITIES") {
	  chain.list = true;
	  chain.builtin = builtin("token");
	  return chain;
	}
	throw Unsupported{"built-in type xs:" + current.name.local + " is not supported"};
      }
      return chain;
    }
    const anch::xsd::SimpleType* type = _schemas.simpleType(current.name);
    if(type == nullptr) {
      throw GeneratorError("simple type {" + current.name.uri + "}" + current.name.local + " is not found");
    }
    chain.steps.emplace_back(current.name, type);
    chain.list = chain.list || type->list;
    TypeRef base = type->base;
    current = base;
  }
}

Scalar
Generator::resolveSimple(const TypeRef& ref, const std::string& hint) {
  const Chain chain = chainOf(ref);
  const Builtin& base = *chain.builtin;
  Scalar res;
  res.cpp = std::string(base.cpp);
  res.category = base.category;
  res.collapse = base.collapse;
  if(chain.list) {
    if(_options.strict) {
      throw Unsupported{"list type (anch-xml has no list values)"};
    }
    res.cpp = "std::string";
    res.category = Category::TEXT;
    res.lost.push_back("list type is a std::string: its items are not checked");
    return res;
  }
  if(base.name == "decimal") {
    if(_options.strict) {
      throw Unsupported{"xs:decimal is not represented exactly (double)"};
    }
    res.lost.push_back("xs:decimal is a double: its precision is not kept");
  }
  // White spaces: most derived facet
  for(const auto& [name, step] : chain.steps) {
    if(step->facets.whiteSpace) {
      res.collapse = *step->facets.whiteSpace == WhiteSpace::COLLAPSE;
      break;
    }
  }
  // Patterns: dates and UUID patterns of anch::xsd::generate
  std::set<std::string> known;
  if(base.category == Category::DATE) {
    const std::string date(anch::xsd::detail::DATE_PATTERN);
    const std::string time(anch::xsd::detail::TIME_PATTERN);
    const std::string offset(anch::xsd::detail::OFFSET_PATTERN);
    known = {date + "T" + time + offset, date, time + offset};
    if(base.name == "time" && hasPattern(chain, time)) {
      res.cpp = "anch::date::Time";
      known.insert(time);
    }
    if(!_options.date) {
      res.cpp = "std::string";
      res.category = Category::TEXT;
    } else {
      _date = _date || res.cpp == "anch::date::DateTime";
      _day = _day || res.cpp == "anch::date::Date";
      _time = _time || res.cpp == "anch::date::Time";
      _offsetTime = _offsetTime || res.cpp == "anch::date::OffsetTime";
    }
  } else if(base.category == Category::STRING && _options.uuid
	    && hasPattern(chain, std::string(anch::xsd::detail::UUID_PATTERN))) {
    res.cpp = "anch::UUID";
    res.category = Category::UUID;
    res.collapse = false;
    known.insert(std::string(anch::xsd::detail::UUID_PATTERN));
    _uuid = true;
  }
  // Enumeration: most derived one
  if(res.category == Category::STRING) {
    for(const auto& [name, step] : chain.steps) {
      if(!step->facets.enumeration.empty()) {
	res.enumeration = enumeration(name, *step, name.empty() ? hint : pascal(name.local));
	res.cpp = res.enumeration;
	res.collapse = false;
	break;
      }
    }
  }
  // Built-in bounds
  if(_options.constraints && !base.min.empty()) {
    res.constraints.push_back("anch::val::minimum<" + res.cpp + ">(" + std::string(base.min) + ")");
  }
  if(_options.constraints && !base.max.empty()) {
    res.constraints.push_back("anch::val::maximum<" + res.cpp + ">(" + std::string(base.max) + ")");
  }
  // Facets, from the base type
  for(auto iter = chain.steps.rbegin() ; iter != chain.steps.rend() ; ++iter) {
    facets(res, iter->second->facets, known);
  }
  if(!_options.constraints) {
    res.constraints.clear();
    res.lost.clear();
  }
  return res;
}

bool
Generator::hasPattern(const Chain& chain, const std::string& pattern) {
  return std::any_of(chain.steps.begin(), chain.steps.end(), [&pattern](const auto& step) {
    return step.second->facets.patterns.size() == 1 && step.second->facets.patterns.front() == pattern;
  });
}

std::string
Generator::enumeration(const QName& name, const anch::xsd::SimpleType& type, const std::string& hint) {
  if(!name.empty()) {
    auto iter = _namedEnums.find(name);
    if(iter != _namedEnums.end()) {
      return iter->second;
    }
  } else if(auto iter = _anonymousEnums.find(&type) ; iter != _anonymousEnums.end()) {
    return iter->second;
  }
  Enumeration res;
  res.name = uniqueName(hint);
  res.description = type.documentation;
  std::set<std::string> identifiers;
  std::set<std::string> values;
  for(const std::string& value : type.facets.enumeration) {
    if(!values.insert(value).second) {
      continue;
    }
    std::string identifier = enumValueName(value);
    const std::string base = identifier;
    for(std::size_t index = 2 ; identifiers.contains(identifier) ; ++index) {
      identifier = base + "_" + std::to_string(index);
    }
    identifiers.insert(identifier);
    res.values.emplace_back(value, identifier);
  }
  if(!name.empty()) {
    _namedEnums.emplace(name, res.name);
  } else {
    _anonymousEnums.emplace(&type, res.name);
  }
  _enums.push_back(std::move(res));
  return _enums.back().name;
}

void
Generator::facets(Scalar& res, const anch::xsd::Facets& facets, const std::set<std::string>& known) {
  const bool string = res.category == Category::STRING && res.enumeration.empty();
  const bool number = res.category == Category::INTEGER || res.category == Category::FLOAT;
  // Lengths
  const auto length = [&res, string](const std::optional<std::size_t>& value, std::string_view name) {
    if(!value) {
      return;
    }
    if(string) {
      res.constraints.push_back("anch::val::" + std::string(name) + "(" + std::to_string(*value) + ")");
    } else if(res.enumeration.empty()) {
      res.lost.push_back(std::string(name) + " " + std::to_string(*value) + " is not generated");
    }
  };
  length(facets.length, "length");
  length(facets.minLength, "minLength");
  length(facets.maxLength, "maxLength");
  // Patterns (OR of a step)
  std::vector<std::string> patterns;
  for(const std::string& pattern : facets.patterns) {
    if(!known.contains(pattern)) {
      patterns.push_back(pattern);
    }
  }
  if(!patterns.empty()) {
    if(string) {
      std::string pattern = patterns.front();
      if(patterns.size() > 1) {
	pattern.clear();
	for(const std::string& item : patterns) {
	  pattern += (pattern.empty() ? "(" : "|(") + item + ")";
	}
      }
      res.constraints.push_back("anch::val::xsdPattern(" + literal(pattern) + ")");
    } else if(res.enumeration.empty()) {
      res.lost.push_back("pattern '" + join(patterns, "' or '") + "' is not generated");
    }
  }
  // Enumeration of numbers (strings are enum classes)
  if(!facets.enumeration.empty() && res.enumeration.empty()) {
    std::vector<std::string> values;
    bool valid = number;
    for(const std::string& value : facets.enumeration) {
      const std::optional<std::string> text = (res.category == Category::INTEGER) ? integerLiteral(value, res.cpp)
	: (res.category == Category::FLOAT ? floatLiteral(value) : std::nullopt);
      valid = valid && text.has_value();
      values.push_back(text.value_or(""));
    }
    if(valid) {
      res.constraints.push_back("anch::val::allowed<" + res.cpp + ">({" + join(values, ", ") + "})");
    } else {
      res.lost.push_back("enumeration is not generated");
    }
  }
  // Bounds
  const auto bound = [&res, number](const std::optional<std::string>& value, std::string_view facet,
				    std::string_view constraint) {
    if(!value) {
      return;
    }
    std::optional<std::string> text;
    if(res.category == Category::INTEGER) {
      text = integerLiteral(*value, res.cpp);
    } else if(res.category == Category::FLOAT) {
      text = floatLiteral(*value);
    }
    if(!number || !text) {
      res.lost.push_back(std::string(facet) + " " + *value + " is not generated");
      return;
    }
    const std::string type = (res.category == Category::FLOAT) ? "double" : res.cpp;
    res.constraints.push_back("anch::val::" + std::string(constraint) + "<" + type + ">(" + *text + ")");
  };
  bound(facets.minInclusive, "minInclusive", "minimum");
  bound(facets.minExclusive, "minExclusive", "exclusiveMinimum");
  bound(facets.maxInclusive, "maxInclusive", "maximum");
  bound(facets.maxExclusive, "maxExclusive", "exclusiveMaximum");
  // Digits: not on floating point numbers (xs:double has no digits facets, anch::xsd::generate would write them
  // as annotations and the models of its schemas would not have them)
  const auto digits = [&res](const std::optional<std::size_t>& value, std::string_view name) {
    if(!value) {
      return;
    }
    if(res.category == Category::INTEGER) {
      res.constraints.push_back("anch::val::" + std::string(name) + "(" + std::to_string(*value) + ")");
    } else if(res.category == Category::FLOAT) {
      res.lost.push_back(std::string(name) + " " + std::to_string(*value) + " is not generated (floating point number)");
    } else {
      res.lost.push_back(std::string(name) + " " + std::to_string(*value) + " is not generated");
    }
  };
  digits(facets.totalDigits, "totalDigits");
  digits(facets.fractionDigits, "fractionDigits");
}

std::optional<std::string>
Generator::initializer(const Scalar& scalar, const std::string& value) {
  switch(scalar.category) {
  case Category::STRING:
    if(!scalar.enumeration.empty()) {
      const std::string text = trim(value);
      for(const Enumeration& enumeration : _enums) {
	if(enumeration.name != scalar.enumeration) {
	  continue;
	}
	for(const auto& [allowed, identifier] : enumeration.values) {
	  if(allowed == text) {
	    return " = " + scalar.enumeration + "::" + identifier;
	  }
	}
      }
      return std::nullopt;
    }
    return " = " + literal(scalar.collapse ? trim(value) : value);
  case Category::TEXT:
    return " = " + literal(trim(value));
  case Category::BOOLEAN: {
    const std::string text = trim(value);
    if(text == "true" || text == "1") {
      return std::string(" = true");
    }
    if(text == "false" || text == "0") {
      return std::string(" = false");
    }
    return std::nullopt;
  }
  case Category::INTEGER: {
    const std::optional<std::string> text = integerLiteral(value, scalar.cpp);
    return text ? std::optional<std::string>(" = " + *text) : std::nullopt;
  }
  case Category::FLOAT: {
    std::optional<std::string> text = floatLiteral(value);
    if(text && text->find_first_of(".e") == std::string::npos) {
      *text += ".0";
    }
    if(text && scalar.cpp == "float") {
      *text += "f";
    }
    return text ? std::optional<std::string>(" = " + *text) : std::nullopt;
  }
  default:
    return std::nullopt;
  }
}

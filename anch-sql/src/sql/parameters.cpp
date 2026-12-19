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
#include "sql/parameters.hpp"

#include <algorithm>
#include <charconv>
#include <format>
#include <type_traits>
#include <variant>


using anch::sql::Parameter;
using anch::sql::Value;
using anch::sql::Parameters;

// Values conversion +
Value
anch::sql::toParameter(int16_t value) {
  return static_cast<int64_t>(value);
}

Value
anch::sql::toParameter(uint16_t value) {
  return static_cast<uint64_t>(value);
}

Value
anch::sql::toParameter(int32_t value) {
  return static_cast<int64_t>(value);
}

Value
anch::sql::toParameter(uint32_t value) {
  return static_cast<uint64_t>(value);
}

Value
anch::sql::toParameter(int64_t value) {
  return value;
}

Value
anch::sql::toParameter(uint64_t value) {
  return value;
}

Value
anch::sql::toParameter(double value) {
  return value;
}

Value
anch::sql::toParameter(const std::string& value) {
  return value;
}

Value
anch::sql::toParameter(const char* value) {
  if(value == NULL) {
    return Value();
  }
  return std::string(value);
}

Value
anch::sql::toParameter(const anch::date::Date& value) {
  return value;
}

Value
anch::sql::toParameter(const anch::date::Time& value) {
  return value;
}

Value
anch::sql::toParameter(const anch::date::OffsetTime& value) {
  return value;
}

Value
anch::sql::toParameter(const anch::date::DateTime& value) {
  return value;
}

Value
anch::sql::toParameter(const anch::sql::Bytes& value) {
  return value;
}

#ifdef ANCH_UUID
Value
anch::sql::toParameter(const anch::UUID& value) {
  return value;
}
#endif

std::optional<std::string>
anch::sql::toText(const Value& value) {
  return std::visit([](const auto& alternative) -> std::optional<std::string> {
    using T = std::remove_cvref_t<decltype(alternative)>;
    if constexpr (std::same_as<T, std::monostate>) {
      return std::nullopt;
    } else if constexpr (std::same_as<T, bool>) {
      return std::string(alternative ? "1" : "0");
    } else if constexpr (std::same_as<T, int64_t> || std::same_as<T, uint64_t>) {
      return std::to_string(alternative);
    } else if constexpr (std::same_as<T, double>) {
      char buffer[32];
      auto result = std::to_chars(buffer, buffer + sizeof(buffer), alternative);
      return std::string(buffer, result.ptr);
    } else if constexpr (std::same_as<T, std::string>) {
      return alternative;
    } else if constexpr (std::same_as<T, anch::sql::Bytes>) {
      return std::string(reinterpret_cast<const char*>(alternative.data()), alternative.size());
    } else if constexpr (std::same_as<T, anch::date::DateTime>) {
      // ISO 8601 in UTC with microseconds: fixed size (ordered as text), understood by databases and SQLite functions
      const anch::date::DateFields fields = alternative.fields(anch::date::Zone::UTC);
      return std::format("{:04}-{:02}-{:02}T{:02}:{:02}:{:02}.{:03}{:03}Z", fields.year, fields.month, fields.day, fields.hour, fields.minute,
			 fields.second, fields.millisecond, fields.microsecond);
#ifdef ANCH_UUID
    } else if constexpr (std::same_as<T, anch::UUID>) {
      return alternative.toString();
#endif
    } else { // Date, Time, OffsetTime
      return alternative.format();
    }
  }, value);
}

const char*
anch::sql::typeName(const Value& value) noexcept {
  return std::visit([](const auto& alternative) -> const char* {
    using T = std::remove_cvref_t<decltype(alternative)>;
    if constexpr (std::same_as<T, std::monostate>) {
      return "NULL";
    } else if constexpr (std::same_as<T, bool>) {
      return "bool";
    } else if constexpr (std::same_as<T, int64_t>) {
      return "int64_t";
    } else if constexpr (std::same_as<T, uint64_t>) {
      return "uint64_t";
    } else if constexpr (std::same_as<T, double>) {
      return "double";
    } else if constexpr (std::same_as<T, std::string>) {
      return "string";
    } else if constexpr (std::same_as<T, anch::sql::Bytes>) {
      return "bytes";
    } else if constexpr (std::same_as<T, anch::date::Date>) {
      return "date";
    } else if constexpr (std::same_as<T, anch::date::Time>) {
      return "time";
    } else if constexpr (std::same_as<T, anch::date::OffsetTime>) {
      return "time with offset";
    } else if constexpr (std::same_as<T, anch::date::DateTime>) {
      return "date time";
    } else {
      return "UUID";
    }
  }, value);
}

std::string
anch::sql::arrayLiteral(const anch::sql::ParameterList& elements) {
  std::string literal("{");
  for(std::size_t i = 0 ; i < elements.size() ; ++i) {
    if(i > 0) {
      literal += ',';
    }
    const std::optional<std::string> text = anch::sql::toText(elements[i]);
    if(!text.has_value()) {
      literal += "NULL";
      continue;
    }
    literal += '"';
    for(char c : *text) {
      if(c == '"' || c == '\\') {
	literal += '\\';
      }
      literal += c;
    }
    literal += '"';
  }
  literal += '}';
  return literal;
}
// Values conversion -

// Parameters +
Parameters::Parameters(std::initializer_list<Parameter> parameters): _parameters() {
  _parameters.reserve(parameters.size());
  for(const Parameter& parameter : parameters) { // copied: the elements of an initializer list are constant
    auto iter = std::find_if(_parameters.begin(), _parameters.end(), [&parameter](const Parameter& added) { return added.name == parameter.name; });
    if(iter == _parameters.end()) {
      _parameters.push_back(parameter);
    } else { // a parameter given twice keeps its last value
      iter->value = parameter.value;
      iter->list = parameter.list;
    }
  }
}

Parameters&
Parameters::addNull(std::string_view name) {
  put(name, anch::sql::BoundValue{Value(), std::nullopt});
  return *this;
}

Parameters&
Parameters::add(Parameter parameter) {
  put(parameter.name, anch::sql::BoundValue{std::move(parameter.value), std::move(parameter.list)});
  return *this;
}

const std::vector<Parameter>&
Parameters::values() const noexcept {
  return _parameters;
}

void
Parameters::put(std::string_view name, anch::sql::BoundValue value) {
  auto iter = std::find_if(_parameters.begin(), _parameters.end(), [name](const Parameter& parameter) { return parameter.name == name; });
  if(iter == _parameters.end()) {
    _parameters.push_back(Parameter(std::string(name), std::nullopt));
    iter = _parameters.end() - 1;
  }
  iter->value = std::move(value.value);
  iter->list = std::move(value.list);
}
// Parameters -

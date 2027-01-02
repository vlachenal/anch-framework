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
#include "sql/resultSet.hpp"

#include "date/rfc3339.hpp"
#include "sql/connection.hpp"

#include <charconv>
#include <cmath>
#include <concepts>
#include <limits>
#include <utility>
#include <variant>
#include <stdexcept>
#include <system_error>


using anch::sql::ResultSet;


ResultSet::ResultSet() noexcept: _columnNames(), _connection(NULL), _statement(NULL) {
  // Nothing to do
}

bool
ResultSet::next() {
  if(_connection == NULL) {
    return fetchNext();
  }
  return _connection->guard([this]() { return fetchNext(); });
}

std::optional<std::size_t>
ResultSet::rowCount() const noexcept {
  return std::nullopt;
}

void
ResultSet::invalidateStatement() noexcept {
  if(_statement != NULL) {
    _statement->invalidate();
  }
}

ResultSet::~ResultSet() noexcept {
  if(_statement != NULL) {
    --_statement->_openResults;
  }
}

std::vector<std::string>
ResultSet::columns() const {
  return _columnNames;
}

std::optional<std::size_t>
ResultSet::columnIndex(const std::string& name) const {
  for(std::size_t idx = _columnNames.size() ; idx > 0 ; --idx) { // the last column of this name
    if(_columnNames[idx - 1] == name) {
      return idx - 1;
    }
  }
  return std::nullopt;
}

const anch::date::DateFormatter&
ResultSet::getDefaultTimestampFormatter() {
  static anch::date::DateFormatter formatter("%Y-%m-%d %H:%M:%S.%s");
  return formatter;
}

namespace {

  /*!
   * Parse SQL date ( \c YYYY-MM-DD )
   *
   * \param value the value
   *
   * \return the date
   *
   * \throw anch::sql::SqlException invalid date (non fatal)
   */
  anch::date::Date
  parseDate(const std::string& value) {
    try {
      return anch::date::Date::parse(value);
    } catch(const std::invalid_argument& error) {
      throw anch::sql::SqlException(std::string("Invalid SQL date: ") + error.what(), true);
    }
  }

  /*!
   * Parse SQL time ( \c HH:MM:SS[.fraction] ; MySQL durations of 24 hours or more are not times of day)
   *
   * \param value the value
   *
   * \return the time
   *
   * \throw anch::sql::SqlException invalid time (non fatal)
   */
  anch::date::Time
  parseTime(const std::string& value) {
    try {
      return anch::date::Time::parse(value);
    } catch(const std::invalid_argument& error) {
      throw anch::sql::SqlException(std::string("Invalid SQL time: ") + error.what(), true);
    }
  }

  /*!
   * Parse SQL time with offset (RFC 3339 \c full-time ; PostgreSQL writes offsets without minutes ( \c +01 ) and
   * historic offsets with seconds ( \c +00:09:21 , truncated to the minute))
   *
   * \param value the value
   *
   * \return the time
   *
   * \throw anch::sql::SqlException invalid time (non fatal)
   */
  anch::date::OffsetTime
  parseOffsetTime(const std::string& value) {
    std::string text(value);
    const std::size_t sign = text.find_last_of("+-");
    if(sign != std::string::npos) {
      const std::size_t length = text.size() - sign - 1;
      if(length == 2) {         // +HH
	text += ":00";
      } else if(length == 8) {  // +HH:MM:SS
	text.resize(sign + 6);
      }
    }
    try {
      return anch::date::OffsetTime::parse(text);
    } catch(const std::invalid_argument& error) {
      throw anch::sql::SqlException(std::string("Invalid SQL time with offset: ") + error.what(), true);
    }
  }

  /*!
   * Parse SQL floating point number (PostgreSQL \c NaN , \c Infinity and \c -Infinity included)
   *
   * \tparam F the floating point type
   *
   * \param value the value
   * \param type the type name (error message)
   *
   * \return the number
   *
   * \throw anch::sql::SqlException invalid number (non fatal)
   */
  template<typename F>
  F
  parseFloating(const std::string& value, const char* type) {
    F res = 0;
    const char* end = value.data() + value.size();
    auto [ptr, error] = std::from_chars(value.data(), end, res);
    if(error != std::errc() || ptr != end) {
      throw anch::sql::SqlException("Can not convert '" + value + "' into " + type, true);
    }
    return res;
  }

  /*!
   * Parse SQL boolean: \c 1 / \c 0 (MySQL, SQLite), \c t / \c f (PostgreSQL), \c true / \c false (any case)
   *
   * \param value the value
   *
   * \return the boolean
   *
   * \throw anch::sql::SqlException invalid boolean (non fatal)
   */
  bool
  parseBool(const std::string& value) {
    std::string lower(value);
    for(char& c : lower) {
      c = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    }
    if(lower == "1" || lower == "t" || lower == "true") {
      return true;
    }
    if(lower == "0" || lower == "f" || lower == "false") {
      return false;
    }
    throw anch::sql::SqlException("Can not convert '" + value + "' into bool", true);
  }

#ifdef ANCH_UUID
  /*!
   * Parse SQL UUID ( \c xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx )
   *
   * \param value the value
   *
   * \return the UUID
   *
   * \throw anch::sql::SqlException invalid UUID (non fatal)
   */
  anch::UUID
  parseUuid(const std::string& value) {
    try {
      return anch::UUID(value);
    } catch(const std::invalid_argument& error) {
      throw anch::sql::SqlException(std::string("Invalid SQL UUID: ") + error.what(), true);
    }
  }
#endif


  /*!
   * Description of a value for error messages: its text and its type
   *
   * \param value the value
   *
   * \return the description
   */
  std::string
  describe(const anch::sql::Value& value) {
    std::optional<std::string> text = anch::sql::toText(value);
    if(std::holds_alternative<std::string>(value)) {
      return "'" + *text + "'";
    }
    return "'" + text.value_or("NULL") + "' (" + anch::sql::typeName(value) + ")";
  }

  /*!
   * Raise a conversion error
   *
   * \param value the value
   * \param type the requested type name
   *
   * \throw anch::sql::SqlException always (non fatal)
   */
  [[noreturn]] void
  cannotConvert(const anch::sql::Value& value, const char* type) {
    throw anch::sql::SqlException("Can not convert " + describe(value) + " into " + type, true);
  }

  /*!
   * Convert value to integer: integers in the range of the type, integral floating point numbers, booleans and
   * texts of integers
   *
   * \tparam I the integer type
   *
   * \param value the value (not \c NULL )
   * \param type the type name (error message)
   *
   * \return the integer
   *
   * \throw anch::sql::SqlException value which is not an integer of the type range (non fatal)
   */
  template<std::integral I>
  I
  toInteger(const anch::sql::Value& value, const char* type) {
    if(const int64_t* integer = std::get_if<int64_t>(&value) ; integer != nullptr) {
      if(std::in_range<I>(*integer)) {
	return static_cast<I>(*integer);
      }
    } else if(const uint64_t* unsignedInteger = std::get_if<uint64_t>(&value) ; unsignedInteger != nullptr) {
      if(std::in_range<I>(*unsignedInteger)) {
	return static_cast<I>(*unsignedInteger);
      }
    } else if(const bool* boolean = std::get_if<bool>(&value) ; boolean != nullptr) {
      return static_cast<I>(*boolean ? 1 : 0);
    } else if(const double* floating = std::get_if<double>(&value) ; floating != nullptr) {
      const long double number = static_cast<long double>(*floating);
      if(std::isfinite(*floating) && std::trunc(*floating) == *floating
	 && number >= static_cast<long double>(std::numeric_limits<I>::min())
	 && number <= static_cast<long double>(std::numeric_limits<I>::max())) {
	return static_cast<I>(*floating);
      }
    } else if(const std::string* text = std::get_if<std::string>(&value) ; text != nullptr) {
      I res = 0;
      const char* end = text->data() + text->size();
      auto [ptr, error] = std::from_chars(text->data(), end, res);
      if(error == std::errc() && ptr == end) {
	return res;
      }
    }
    cannotConvert(value, type);
  }

  /*!
   * Convert value to floating point number: numbers and their texts ( \c NaN , \c Infinity included), rounded to
   * the nearest number of the type
   *
   * \tparam F the floating point type
   *
   * \param value the value (not \c NULL )
   * \param type the type name (error message)
   *
   * \return the number
   *
   * \throw anch::sql::SqlException value which is not a number, or out of the range of the type (non fatal)
   */
  template<std::floating_point F>
  F
  toFloating(const anch::sql::Value& value, const char* type) {
    if(const double* floating = std::get_if<double>(&value) ; floating != nullptr) {
      const F res = static_cast<F>(*floating);
      if(std::isinf(res) && !std::isinf(*floating)) { // too large for float
	cannotConvert(value, type);
      }
      return res;
    }
    if(const int64_t* integer = std::get_if<int64_t>(&value) ; integer != nullptr) {
      return static_cast<F>(*integer);
    }
    if(const uint64_t* unsignedInteger = std::get_if<uint64_t>(&value) ; unsignedInteger != nullptr) {
      return static_cast<F>(*unsignedInteger);
    }
    if(const std::string* text = std::get_if<std::string>(&value) ; text != nullptr) {
      return parseFloating<F>(*text, type);
    }
    cannotConvert(value, type);
  }

  /*!
   * Convert value to boolean: booleans, \c 0 / \c 1 integers and their texts ( \c t / \c f , \c true / \c false )
   *
   * \param value the value (not \c NULL )
   *
   * \return the boolean
   *
   * \throw anch::sql::SqlException value which is not a boolean (non fatal)
   */
  bool
  toBool(const anch::sql::Value& value) {
    if(const bool* boolean = std::get_if<bool>(&value) ; boolean != nullptr) {
      return *boolean;
    }
    if(const int64_t* integer = std::get_if<int64_t>(&value) ; integer != nullptr && (*integer == 0 || *integer == 1)) {
      return *integer == 1;
    }
    if(const uint64_t* unsignedInteger = std::get_if<uint64_t>(&value) ; unsignedInteger != nullptr
       && (*unsignedInteger == 0 || *unsignedInteger == 1)) {
      return *unsignedInteger == 1;
    }
    if(const std::string* text = std::get_if<std::string>(&value) ; text != nullptr) {
      return parseBool(*text);
    }
    cannotConvert(value, "bool");
  }

  /*!
   * Convert value to a type read from its text
   *
   * \tparam T the type
   *
   * \param value the value (not \c NULL )
   * \param parse the text parser
   * \param type the type name (error message)
   *
   * \return the converted value
   *
   * \throw anch::sql::SqlException value of another type (non fatal)
   */
  template<typename T, typename P>
  T
  toParsed(const anch::sql::Value& value, P&& parse, const char* type) {
    if(const T* same = std::get_if<T>(&value) ; same != nullptr) {
      return *same;
    }
    if(const std::string* text = std::get_if<std::string>(&value) ; text != nullptr) {
      return parse(*text);
    }
    cannotConvert(value, type);
  }

  /*!
   * Convert value to string: texts, bytes, and the text of other values ( \ref anch::sql::toText )
   *
   * \param value the value (not \c NULL )
   *
   * \return the string
   */
  std::string
  toString(anch::sql::Value&& value) {
    if(std::string* text = std::get_if<std::string>(&value) ; text != nullptr) {
      return std::move(*text);
    }
    return anch::sql::toText(value).value_or(std::string());
  }

  /*!
   * Convert value to bytes: bytes and texts
   *
   * \param value the value (not \c NULL )
   *
   * \return the bytes
   *
   * \throw anch::sql::SqlException value of another type (non fatal)
   */
  anch::sql::Bytes
  toBytes(anch::sql::Value&& value) {
    if(anch::sql::Bytes* bytes = std::get_if<anch::sql::Bytes>(&value) ; bytes != nullptr) {
      return std::move(*bytes);
    }
    if(const std::string* text = std::get_if<std::string>(&value) ; text != nullptr) {
      const std::byte* data = reinterpret_cast<const std::byte*>(text->data());
      return anch::sql::Bytes(data, data + text->size());
    }
    cannotConvert(value, "bytes");
  }

}

namespace {

  /*!
   * Parse a point in time: ISO 8601 with an offset ( \c YYYY-MM-DDTHH:MM:SS.ffffffZ , written by drivers without
   * date type) or text of the timestamp formatter (local time)
   *
   * \param text the text
   * \param formatter the timestamp formatter
   *
   * \return the point in time
   *
   * \throw anch::sql::SqlException invalid text (non fatal)
   */
  anch::date::DateTime
  parseDateTime(const std::string& text, const anch::date::DateFormatter& formatter) {
    try {
      if(text.size() > 10 && (text[10] == 'T' || text[10] == 't')) {
	return anch::date::rfc3339::parseDateTime(text);
      }
      return formatter.parse(text);
    } catch(const std::invalid_argument& error) {
      throw anch::sql::SqlException(std::string("Invalid SQL date time: ") + error.what(), true);
    }
  }

}

// SQL field conversion specializations +
void
ResultSet::checkIndex(std::size_t idx) const {
  if(idx >= _columnNames.size()) {
    std::ostringstream msg;
    msg << "Index out of range: try to retrieve index " << idx
	<< " but result set contains " << _columnNames.size() << " fields";
    throw SqlException(msg.str(), true);
  }
}

std::size_t
ResultSet::fieldIndex(const std::string& field) const {
  std::optional<std::size_t> idx = columnIndex(field);
  if(!idx.has_value()) {
    std::ostringstream msg;
    msg << "Field " << field << " does not exist in result set. Available fields are [";
    for(std::size_t i = 0 ; i < _columnNames.size() ; ++i) {
      if(i > 0) {
	msg << ',';
      }
      msg << _columnNames[i];
    }
    msg << ']';
    throw SqlException(msg.str());
  }
  return *idx;
}

anch::sql::Value
ResultSet::fieldValue(std::size_t idx) {
  checkIndex(idx);
  return getValue(idx);
}

bool
ResultSet::readString(std::size_t idx, std::string& out) {
  anch::sql::Value value = getValue(idx);
  if(anch::sql::isNull(value)) {
    return true;
  }
  out = toString(std::move(value));
  return false;
}

namespace anch::sql {

  template<>
  bool
  ResultSet::get<std::string>(std::size_t idx, std::string& out) {
    checkIndex(idx);
    return readString(idx, out);
  }

  template<>
  std::optional<std::string>
  ResultSet::get<std::string>(std::size_t idx) {
    checkIndex(idx);
    std::string out;
    if(readString(idx, out)) {
      return std::nullopt;
    }
    return out;
  }

  template<>
  bool
  ResultSet::get<int64_t>(std::size_t idx, int64_t& out) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return true;
    }
    out = toInteger<int64_t>(value, "int64_t");
    return false;
  }

  template<>
  std::optional<int64_t>
  ResultSet::get<int64_t>(std::size_t idx) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return std::nullopt;
    }
    return toInteger<int64_t>(value, "int64_t");
  }

  template<>
  bool
  ResultSet::get<int32_t>(std::size_t idx, int32_t& out) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return true;
    }
    out = toInteger<int32_t>(value, "int32_t");
    return false;
  }

  template<>
  std::optional<int32_t>
  ResultSet::get<int32_t>(std::size_t idx) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return std::nullopt;
    }
    return toInteger<int32_t>(value, "int32_t");
  }

  template<>
  bool
  ResultSet::get<int16_t>(std::size_t idx, int16_t& out) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return true;
    }
    out = toInteger<int16_t>(value, "int16_t");
    return false;
  }

  template<>
  std::optional<int16_t>
  ResultSet::get<int16_t>(std::size_t idx) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return std::nullopt;
    }
    return toInteger<int16_t>(value, "int16_t");
  }

  template<>
  bool
  ResultSet::get<uint64_t>(std::size_t idx, uint64_t& out) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return true;
    }
    out = toInteger<uint64_t>(value, "uint64_t");
    return false;
  }

  template<>
  std::optional<uint64_t>
  ResultSet::get<uint64_t>(std::size_t idx) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return std::nullopt;
    }
    return toInteger<uint64_t>(value, "uint64_t");
  }

  template<>
  bool
  ResultSet::get<uint32_t>(std::size_t idx, uint32_t& out) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return true;
    }
    out = toInteger<uint32_t>(value, "uint32_t");
    return false;
  }

  template<>
  std::optional<uint32_t>
  ResultSet::get<uint32_t>(std::size_t idx) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return std::nullopt;
    }
    return toInteger<uint32_t>(value, "uint32_t");
  }

  template<>
  bool
  ResultSet::get<uint16_t>(std::size_t idx, uint16_t& out) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return true;
    }
    out = toInteger<uint16_t>(value, "uint16_t");
    return false;
  }

  template<>
  std::optional<uint16_t>
  ResultSet::get<uint16_t>(std::size_t idx) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return std::nullopt;
    }
    return toInteger<uint16_t>(value, "uint16_t");
  }

  template<>
  bool
  ResultSet::get<double>(std::size_t idx, double& out) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return true;
    }
    out = toFloating<double>(value, "double");
    return false;
  }

  template<>
  std::optional<double>
  ResultSet::get<double>(std::size_t idx) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return std::nullopt;
    }
    return toFloating<double>(value, "double");
  }

  template<>
  bool
  ResultSet::get<float>(std::size_t idx, float& out) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return true;
    }
    out = toFloating<float>(value, "float");
    return false;
  }

  template<>
  std::optional<float>
  ResultSet::get<float>(std::size_t idx) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return std::nullopt;
    }
    return toFloating<float>(value, "float");
  }

  template<>
  bool
  ResultSet::get<bool>(std::size_t idx, bool& out) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return true;
    }
    out = toBool(value);
    return false;
  }

  template<>
  std::optional<bool>
  ResultSet::get<bool>(std::size_t idx) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return std::nullopt;
    }
    return toBool(value);
  }

  template<>
  bool
  ResultSet::get<anch::date::Date>(std::size_t idx, anch::date::Date& out) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return true;
    }
    out = toParsed<anch::date::Date>(value, parseDate, "date");
    return false;
  }

  template<>
  std::optional<anch::date::Date>
  ResultSet::get<anch::date::Date>(std::size_t idx) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return std::nullopt;
    }
    return toParsed<anch::date::Date>(value, parseDate, "date");
  }

  template<>
  bool
  ResultSet::get<anch::date::Time>(std::size_t idx, anch::date::Time& out) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return true;
    }
    out = toParsed<anch::date::Time>(value, parseTime, "time");
    return false;
  }

  template<>
  std::optional<anch::date::Time>
  ResultSet::get<anch::date::Time>(std::size_t idx) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return std::nullopt;
    }
    return toParsed<anch::date::Time>(value, parseTime, "time");
  }

  template<>
  bool
  ResultSet::get<anch::date::OffsetTime>(std::size_t idx, anch::date::OffsetTime& out) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return true;
    }
    out = toParsed<anch::date::OffsetTime>(value, parseOffsetTime, "time with offset");
    return false;
  }

  template<>
  std::optional<anch::date::OffsetTime>
  ResultSet::get<anch::date::OffsetTime>(std::size_t idx) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return std::nullopt;
    }
    return toParsed<anch::date::OffsetTime>(value, parseOffsetTime, "time with offset");
  }

  template<>
  bool
  ResultSet::get<anch::date::DateTime>(std::size_t idx, anch::date::DateTime& out) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return true;
    }
    out = toParsed<anch::date::DateTime>(value, [this](const std::string& text) {
      return parseDateTime(text, getTimestampFormatter());
    }, "date time");
    return false;
  }

  template<>
  std::optional<anch::date::DateTime>
  ResultSet::get<anch::date::DateTime>(std::size_t idx) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return std::nullopt;
    }
    return toParsed<anch::date::DateTime>(value, [this](const std::string& text) {
      return parseDateTime(text, getTimestampFormatter());
    }, "date time");
  }

  template<>
  bool
  ResultSet::get<anch::sql::Bytes>(std::size_t idx, anch::sql::Bytes& out) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return true;
    }
    out = toBytes(std::move(value));
    return false;
  }

  template<>
  std::optional<anch::sql::Bytes>
  ResultSet::get<anch::sql::Bytes>(std::size_t idx) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return std::nullopt;
    }
    return toBytes(std::move(value));
  }

#ifdef ANCH_UUID
  template<>
  bool
  ResultSet::get<anch::UUID>(std::size_t idx, anch::UUID& out) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return true;
    }
    out = toParsed<anch::UUID>(value, parseUuid, "UUID");
    return false;
  }

  template<>
  std::optional<anch::UUID>
  ResultSet::get<anch::UUID>(std::size_t idx) {
    anch::sql::Value value = fieldValue(idx);
    if(anch::sql::isNull(value)) {
      return std::nullopt;
    }
    return toParsed<anch::UUID>(value, parseUuid, "UUID");
  }
#endif

}
// SQL field conversion specializations -

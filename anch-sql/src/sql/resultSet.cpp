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
#include "sql/connection.hpp"

#include "convert.hpp"

#include <charconv>
#include <stdexcept>
#include <system_error>


using anch::sql::ResultSet;


ResultSet::ResultSet() noexcept: _fields(), _connection(NULL), _statement(NULL) {
  // Nothing to do
}

bool
ResultSet::next() {
  if(_connection == NULL) {
    return fetchNext();
  }
  return _connection->guard([this]() { return fetchNext(); });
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
  std::vector<std::string> names(_fields.size());
  for(const auto& [name, idx] : _fields) {
    if(idx < names.size()) {
      names[idx] = name;
    }
  }
  return names;
}

std::optional<std::size_t>
ResultSet::columnIndex(const std::string& name) const {
  auto iter = _fields.find(name);
  if(iter == _fields.end()) {
    return std::nullopt;
  }
  return iter->second;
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

}

// SQL field conversion specializations +
namespace anch::sql {

  template<>
  bool
  ResultSet::get<std::string>(std::size_t idx, std::string& out) {
    if(idx >= _fields.size()) {
      std::ostringstream msg;
      msg << "Index out of range: try to retrieve index " << idx
	  << " but result set contains " << _fields.size() << " fields";
      throw SqlException(msg.str(), true);
    }
    return getValue(idx, out);
  }

  template<>
  bool
  ResultSet::get<int64_t>(std::size_t idx, int64_t& out) {
    bool null = true;
    std::string strVal;
    if(!get(idx, strVal)) {
      null = false;
      try {
	out = anch::convert<int64_t>(strVal);
      } catch(const std::bad_cast& e) {
	std::ostringstream msg;
	msg << "Can not convert '" << strVal << "' into int64_t";
	throw SqlException(msg.str(), true);
      }
    }
    return null;
  }

  template<>
  bool
  ResultSet::get<int32_t>(std::size_t idx, int32_t& out) {
    bool null = true;
    std::string strVal;
    if(!get(idx, strVal)) {
      null = false;
      try {
	out = anch::convert<int32_t>(strVal);
      } catch(const std::bad_cast& e) {
	std::ostringstream msg;
	msg << "Can not convert '" << strVal << "' into int32_t";
	throw SqlException(msg.str(), true);
      }
    }
    return null;
  }

  template<>
  bool
  ResultSet::get<int16_t>(std::size_t idx, int16_t& out) {
    bool null = true;
    std::string strVal;
    if(!get(idx, strVal)) {
      null = false;
      try {
	out = anch::convert<int16_t>(strVal);
      } catch(const std::bad_cast& e) {
	std::ostringstream msg;
	msg << "Can not convert '" << strVal << "' into int16_t";
	throw SqlException(msg.str(), true);
      }
    }
    return null;
  }

  template<>
  bool
  ResultSet::get<uint64_t>(std::size_t idx, uint64_t& out) {
    bool null = true;
    std::string strVal;
    if(!get(idx, strVal)) {
      null = false;
      try {
	out = anch::convert<uint64_t>(strVal);
      } catch(const std::bad_cast& e) {
	std::ostringstream msg;
	msg << "Can not convert '" << strVal << "' into uint64_t";
	throw SqlException(msg.str(), true);
      }
    }
    return null;
  }

  template<>
  bool
  ResultSet::get<uint32_t>(std::size_t idx, uint32_t& out) {
    bool null = true;
    std::string strVal;
    if(!get(idx, strVal)) {
      null = false;
      try {
	out = anch::convert<uint32_t>(strVal);
      } catch(const std::bad_cast& e) {
	std::ostringstream msg;
	msg << "Can not convert '" << strVal << "' into uint32_t";
	throw SqlException(msg.str(), true);
      }
    }
    return null;
  }

  template<>
  bool
  ResultSet::get<uint16_t>(std::size_t idx, uint16_t& out) {
    bool null = true;
    std::string strVal;
    if(!get(idx, strVal)) {
      null = false;
      try {
	out = anch::convert<uint16_t>(strVal);
      } catch(const std::bad_cast& e) {
	std::ostringstream msg;
	msg << "Can not convert '" << strVal << "' into uint16_t";
	throw SqlException(msg.str(), true);
      }
    }
    return null;
  }

  template<>
  bool
  ResultSet::get<double>(std::size_t idx, double& out) {
    std::string strVal;
    if(get(idx, strVal)) {
      return true;
    }
    out = parseFloating<double>(strVal, "double");
    return false;
  }

  template<>
  bool
  ResultSet::get<float>(std::size_t idx, float& out) {
    std::string strVal;
    if(get(idx, strVal)) {
      return true;
    }
    out = parseFloating<float>(strVal, "float");
    return false;
  }

  template<>
  bool
  ResultSet::get<bool>(std::size_t idx, bool& out) {
    std::string strVal;
    if(get(idx, strVal)) {
      return true;
    }
    out = parseBool(strVal);
    return false;
  }

  template<>
  bool
  ResultSet::get<anch::date::Date>(std::size_t idx, anch::date::Date& out) {
    bool null = true;
    std::string strVal;
    if(!get(idx, strVal)) {
      null = false;
      out = parseDate(strVal);
    }
    return null;
  }

  template<>
  bool
  ResultSet::get<anch::date::Time>(std::size_t idx, anch::date::Time& out) {
    bool null = true;
    std::string strVal;
    if(!get(idx, strVal)) {
      null = false;
      out = parseTime(strVal);
    }
    return null;
  }

  template<>
  bool
  ResultSet::get<anch::date::OffsetTime>(std::size_t idx, anch::date::OffsetTime& out) {
    std::string strVal;
    if(get(idx, strVal)) {
      return true;
    }
    out = parseOffsetTime(strVal);
    return false;
  }

  template<>
  bool
  ResultSet::get<anch::date::DateTime>(std::size_t idx, anch::date::DateTime& out) {
    bool null = true;
    std::string strVal;
    if(!get(idx, strVal)) {
      null = false;
      getTimestampFormatter().parse(strVal, out);
    }
    return null;
  }

#ifdef ANCH_UUID
  template<>
  bool
  ResultSet::get<anch::UUID>(std::size_t idx, anch::UUID& out) {
    bool null = true;
    std::string strVal;
    if(!get(idx, strVal)) {
      null = false;
      out = parseUuid(strVal);
    }
    return null;
  }
#endif

  template<>
  std::optional<std::string>
  ResultSet::get<std::string>(std::size_t idx) {
    if(idx >= _fields.size()) {
      std::ostringstream msg;
      msg << "Index out of range: try to retrieve index " << idx
	  << " but result set contains " << _fields.size() << " fields";
      throw SqlException(msg.str(), true);
    }
    return getValue(idx);
  }

  template<>
  std::optional<int64_t>
  ResultSet::get<int64_t>(std::size_t idx) {
    std::optional<int64_t> res;
    std::optional<std::string> strRes = get<std::string>(idx);
    if(strRes) {
      try {
	res = anch::convert<int64_t>(strRes.value());
      } catch(const std::bad_cast& e) {
	std::ostringstream msg;
	msg << "Can not convert '" << strRes.value() << "' into int64_t";
	throw SqlException(msg.str(), true);
      }
    }
    return res;
  }

  template<>
  std::optional<int32_t>
  ResultSet::get<int32_t>(std::size_t idx) {
    std::optional<int32_t> res;
    std::optional<std::string> strRes = get<std::string>(idx);
    if(strRes) {
      try {
	res = anch::convert<int32_t>(strRes.value());
      } catch(const std::bad_cast& e) {
	std::ostringstream msg;
	msg << "Can not convert '" << strRes.value() << "' into int32_t";
	throw SqlException(msg.str(), true);
      }
    }
    return res;
  }

  template<>
  std::optional<int16_t>
  ResultSet::get<int16_t>(std::size_t idx) {
    std::optional<int16_t> res;
    std::optional<std::string> strRes = get<std::string>(idx);
    if(strRes) {
      try {
	res = anch::convert<int16_t>(strRes.value());
      } catch(const std::bad_cast& e) {
	std::ostringstream msg;
	msg << "Can not convert '" << strRes.value() << "' into int16_t";
	throw SqlException(msg.str(), true);
      }
    }
    return res;
  }

  template<>
  std::optional<uint64_t>
  ResultSet::get<uint64_t>(std::size_t idx) {
    std::optional<uint64_t> res;
    std::optional<std::string> strRes = get<std::string>(idx);
    if(strRes) {
      try {
	res = anch::convert<uint64_t>(strRes.value());
      } catch(const std::bad_cast& e) {
	std::ostringstream msg;
	msg << "Can not convert '" << strRes.value() << "' into uint64_t";
	throw SqlException(msg.str(), true);
      }
    }
    return res;
  }

  template<>
  std::optional<uint32_t>
  ResultSet::get<uint32_t>(std::size_t idx) {
    std::optional<uint32_t> res;
    std::optional<std::string> strRes = get<std::string>(idx);
    if(strRes) {
      try {
	res = anch::convert<uint32_t>(strRes.value());
      } catch(const std::bad_cast& e) {
	std::ostringstream msg;
	msg << "Can not convert '" << strRes.value() << "' into uint32_t";
	throw SqlException(msg.str(), true);
      }
    }
    return res;
  }

  template<>
  std::optional<uint16_t>
  ResultSet::get<uint16_t>(std::size_t idx) {
    std::optional<uint16_t> res;
    std::optional<std::string> strRes = get<std::string>(idx);
    if(strRes) {
      try {
	res = anch::convert<uint16_t>(strRes.value());
      } catch(const std::bad_cast& e) {
	std::ostringstream msg;
	msg << "Can not convert '" << strRes.value() << "' into uint16_t";
	throw SqlException(msg.str(), true);
      }
    }
    return res;
  }

  template<>
  std::optional<double>
  ResultSet::get<double>(std::size_t idx) {
    std::optional<std::string> strRes = get<std::string>(idx);
    if(!strRes) {
      return std::nullopt;
    }
    return parseFloating<double>(*strRes, "double");
  }

  template<>
  std::optional<float>
  ResultSet::get<float>(std::size_t idx) {
    std::optional<std::string> strRes = get<std::string>(idx);
    if(!strRes) {
      return std::nullopt;
    }
    return parseFloating<float>(*strRes, "float");
  }

  template<>
  std::optional<bool>
  ResultSet::get<bool>(std::size_t idx) {
    std::optional<std::string> strRes = get<std::string>(idx);
    if(!strRes) {
      return std::nullopt;
    }
    return parseBool(*strRes);
  }

  template<>
  std::optional<anch::date::Date>
  ResultSet::get<anch::date::Date>(std::size_t idx) {
    std::optional<anch::date::Date> res;
    std::optional<std::string> strRes = get<std::string>(idx);
    if(strRes) {
      res = parseDate(*strRes);
    }
    return res;
  }

  template<>
  std::optional<anch::date::Time>
  ResultSet::get<anch::date::Time>(std::size_t idx) {
    std::optional<anch::date::Time> res;
    std::optional<std::string> strRes = get<std::string>(idx);
    if(strRes) {
      res = parseTime(*strRes);
    }
    return res;
  }

  template<>
  std::optional<anch::date::OffsetTime>
  ResultSet::get<anch::date::OffsetTime>(std::size_t idx) {
    std::optional<std::string> strRes = get<std::string>(idx);
    if(!strRes) {
      return std::nullopt;
    }
    return parseOffsetTime(*strRes);
  }

  template<>
  std::optional<anch::date::DateTime>
  ResultSet::get<anch::date::DateTime>(std::size_t idx) {
    std::optional<anch::date::DateTime> res;
    std::optional<std::string> strRes = get<std::string>(idx);
    if(strRes) {
      anch::date::DateTime date;
      getTimestampFormatter().parse(strRes.value(), date);
      res = date;
    }
    return res;
  }

#ifdef ANCH_UUID
  template<>
  std::optional<anch::UUID>
  ResultSet::get<anch::UUID>(std::size_t idx) {
    std::optional<anch::UUID> res;
    std::optional<std::string> strRes = get<std::string>(idx);
    if(strRes) {
      res = parseUuid(*strRes);
    }
    return res;
  }
#endif

}
// SQL field conversion specializations -

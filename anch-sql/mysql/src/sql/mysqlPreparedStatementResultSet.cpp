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
#ifdef ANCH_SQL_MYSQL

#include "errmsg.h"

#include "sql/detail/mysqlPreparedStatementResultSet.hpp"
#include "sql/mysqlConnection.hpp"

#include <algorithm>
#include <chrono>
#include <format>
#include <cstring>

#include <string>
#include <cstring>

#include <iostream>

using anch::sql::MySQLPreparedStatementResultSet;
using anch::sql::ResultSet;


namespace {

  /*! Maximum size of a column buffer (longer values are read again with their real size) */
  constexpr unsigned long MAX_BUFFER_SIZE = 4096;

  /*! MySQL binary character set number */
  constexpr unsigned int BINARY_CHARSET = 63;

  /*!
   * Kind of value of a column
   *
   * \param field the column description
   *
   * \return the value kind (texts for \c DECIMAL , \c JSON , \c ENUM , ...)
   */
  MySQLPreparedStatementResultSet::Column::Kind
  kindOf(const MYSQL_FIELD& field) {
    using Kind = MySQLPreparedStatementResultSet::Column::Kind;
    switch(field.type) {
    case MYSQL_TYPE_TINY:
    case MYSQL_TYPE_SHORT:
    case MYSQL_TYPE_INT24:
    case MYSQL_TYPE_LONG:
    case MYSQL_TYPE_LONGLONG:
    case MYSQL_TYPE_YEAR:
      return Kind::INTEGER;
    case MYSQL_TYPE_FLOAT:
    case MYSQL_TYPE_DOUBLE:
      return Kind::REAL;
    case MYSQL_TYPE_DATE:
    case MYSQL_TYPE_NEWDATE:
      return Kind::DATE;
    case MYSQL_TYPE_TIME:
      return Kind::TIME;
    case MYSQL_TYPE_DATETIME:
    case MYSQL_TYPE_TIMESTAMP:
      return Kind::DATETIME;
    case MYSQL_TYPE_TINY_BLOB:
    case MYSQL_TYPE_MEDIUM_BLOB:
    case MYSQL_TYPE_LONG_BLOB:
    case MYSQL_TYPE_BLOB:
    case MYSQL_TYPE_STRING:
    case MYSQL_TYPE_VAR_STRING:
    case MYSQL_TYPE_VARCHAR:
    case MYSQL_TYPE_BIT:
      return field.charsetnr == BINARY_CHARSET ? Kind::BYTES : Kind::TEXT;
    default:
      return Kind::TEXT;
    }
  }

  /*!
   * Text of a MySQL date or time which can not be an anch-date value (zero dates, negative or long durations)
   *
   * \param time the MySQL value
   * \param date \c true to write the date
   * \param clock \c true to write the time
   *
   * \return the text
   */
  std::string
  toText(const MYSQL_TIME& time, bool date, bool clock) {
    std::string text;
    if(date) {
      text += std::format("{:04}-{:02}-{:02}", time.year, time.month, time.day);
    }
    if(clock) {
      text += std::format("{}{}{:02}:{:02}:{:02}", date ? " " : "", time.neg ? "-" : "", time.hour, time.minute, time.second);
      if(time.second_part != 0) {
	text += std::format(".{:06}", time.second_part);
      }
    }
    return text;
  }

  /*!
   * Date value
   *
   * \param time the MySQL value
   *
   * \return the date, text of zero dates
   */
  anch::sql::Value
  toDate(const MYSQL_TIME& time) {
    if(time.month == 0 || time.day == 0) {
      return toText(time, true, false);
    }
    return anch::date::Date(static_cast<int32_t>(time.year), time.month, time.day);
  }

  /*!
   * Time value
   *
   * \param time the MySQL value
   *
   * \return the time, text of negative or long durations
   */
  anch::sql::Value
  toTime(const MYSQL_TIME& time) {
    if(time.neg || time.hour > 23 || time.day != 0) {
      return toText(time, false, true);
    }
    return anch::date::Time(time.hour, time.minute, time.second, static_cast<uint32_t>(time.second_part) * 1000);
  }

  /*!
   * Point in time value (UTC)
   *
   * \param time the MySQL value
   *
   * \return the point in time, text of zero dates or dates out of \c anch::date::DateTime range
   */
  anch::sql::Value
  toDateTime(const MYSQL_TIME& time) {
    using namespace std::chrono;
    if(time.month == 0 || time.day == 0 || time.year < 1678 || time.year > 2261) {
      return toText(time, true, true);
    }
    const sys_days days = year_month_day(year(static_cast<int>(time.year)), month(time.month), day(time.day));
    return anch::date::DateTime(time_point_cast<system_clock::duration>(days + hours(time.hour) + minutes(time.minute) + seconds(time.second)
									+ microseconds(time.second_part)));
  }

}

MySQLPreparedStatementResultSet::MySQLPreparedStatementResultSet(MYSQL_STMT* stmt):
  ResultSet(),
  _stmt(stmt),
  _columns(),
  _values(),
  _lengths(),
  _nulls(),
  _errors(),
  _binds() {
  MYSQL_RES* result = mysql_stmt_result_metadata(_stmt);
  if(result == NULL) {
    if(mysql_stmt_errno(_stmt) != 0) {
      throw anch::sql::mysql::error("Fail to get MySQL statement result metadata", mysql_stmt_errno(_stmt), mysql_stmt_error(_stmt));
    }
    throw SqlException("MySQL statement does not return a result set", true);
  }
  unsigned int nbFields = mysql_num_fields(result);
  _columns.resize(nbFields);
  _values.resize(nbFields);
  _lengths.assign(nbFields, 0);
  _nulls.assign(nbFields, 0);
  _errors.assign(nbFields, 0);
  _binds.resize(nbFields);
  _columnNames.reserve(nbFields);
  if(!_binds.empty()) { // memset of a null pointer (no column) is undefined
    std::memset(_binds.data(), 0, _binds.size() * sizeof(MYSQL_BIND));
  }
  for(unsigned int i = 0 ; i < nbFields ; ++i) {
    MYSQL_FIELD* field = mysql_fetch_field(result);
    _columnNames.emplace_back(field->name);
    Column& column = _columns[i];
    column.kind = kindOf(*field);
    column.isUnsigned = (field->flags & UNSIGNED_FLAG) != 0;
    MYSQL_BIND& bind = _binds[i];
    switch(column.kind) {
    case Column::Kind::INTEGER:
      bind.buffer_type = MYSQL_TYPE_LONGLONG;
      bind.buffer = &column.integer;
      break;
    case Column::Kind::REAL:
      bind.buffer_type = MYSQL_TYPE_DOUBLE;
      bind.buffer = &column.real;
      break;
    case Column::Kind::DATE:
    case Column::Kind::TIME:
    case Column::Kind::DATETIME:
      bind.buffer_type = column.kind == Column::Kind::DATE ? MYSQL_TYPE_DATE
	: (column.kind == Column::Kind::TIME ? MYSQL_TYPE_TIME : MYSQL_TYPE_DATETIME);
      bind.buffer = &column.time;
      break;
    default: // TEXT, BYTES
      column.buffer.resize(std::min(static_cast<unsigned long>(field->length) + 1, MAX_BUFFER_SIZE));
      bind.buffer_type = column.kind == Column::Kind::BYTES ? MYSQL_TYPE_BLOB : MYSQL_TYPE_STRING;
      bind.buffer = column.buffer.data();
      bind.buffer_length = column.buffer.size();
    }
    bind.is_null = &_nulls[i];
    bind.length = &_lengths[i];
    bind.error = &_errors[i];
    bind.is_unsigned = column.isUnsigned ? 1 : 0;
  }
  mysql_free_result(result);
  if(mysql_stmt_bind_result(_stmt, _binds.data()) != 0) {
    throw anch::sql::mysql::error("Fail to bind MySQL statement result", mysql_stmt_errno(_stmt), mysql_stmt_error(_stmt));
  }
}

MySQLPreparedStatementResultSet::~MySQLPreparedStatementResultSet() noexcept {
  mysql_stmt_free_result(_stmt);
}

anch::sql::Value
MySQLPreparedStatementResultSet::getValue(std::size_t idx) {
  return _values[idx];
}


bool
MySQLPreparedStatementResultSet::fetchNext() {
  int res = mysql_stmt_fetch(_stmt);
  if(res == MYSQL_NO_DATA) {
    return false;
  }
  if(res != 0 && res != MYSQL_DATA_TRUNCATED) {
    throw anch::sql::mysql::error("Error while fetching MySQL statement row", mysql_stmt_errno(_stmt), mysql_stmt_error(_stmt));
  }
  for(std::size_t i = 0 ; i < _binds.size() ; ++i) {
    const Column& column = _columns[i];
    if(_nulls[i] != 0) {
      _values[i] = anch::sql::Value();
      continue;
    }
    switch(column.kind) {
    case Column::Kind::INTEGER:
      if(column.isUnsigned) {
	_values[i] = static_cast<uint64_t>(column.integer);
      } else {
	_values[i] = column.integer;
      }
      break;
    case Column::Kind::REAL:
      _values[i] = column.real;
      break;
    case Column::Kind::DATE:
      _values[i] = toDate(column.time);
      break;
    case Column::Kind::TIME:
      _values[i] = toTime(column.time);
      break;
    case Column::Kind::DATETIME:
      _values[i] = toDateTime(column.time);
      break;
    default: // TEXT, BYTES
      {
	std::string text;
	if(_lengths[i] <= column.buffer.size()) {
	  text.assign(column.buffer.data(), _lengths[i]);
	} else { // truncated value: read it again with its real size
	  text.assign(_lengths[i], '\0');
	  unsigned long length = 0;
	  MYSQL_BIND bind;
	  std::memset(&bind, 0, sizeof(bind));
	  bind.buffer_type = _binds[i].buffer_type;
	  bind.buffer = text.data();
	  bind.buffer_length = text.size();
	  bind.length = &length;
	  if(mysql_stmt_fetch_column(_stmt, &bind, static_cast<unsigned int>(i), 0) != 0) {
	    throw anch::sql::mysql::error("Error while fetching MySQL statement column", mysql_stmt_errno(_stmt), mysql_stmt_error(_stmt));
	  }
	}
	if(column.kind == Column::Kind::BYTES) {
	  const std::byte* data = reinterpret_cast<const std::byte*>(text.data());
	  _values[i] = anch::sql::Bytes(data, data + text.size());
	} else {
	  _values[i] = std::move(text);
	}
      }
    }
  }
  return true;
}

const anch::date::DateFormatter&
MySQLPreparedStatementResultSet::getTimestampFormatter() {
  return getDefaultTimestampFormatter();
}

#endif // ANCH_SQL_MYSQL

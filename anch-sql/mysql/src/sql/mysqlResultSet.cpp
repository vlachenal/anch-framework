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

#include "sql/detail/mysqlResultSet.hpp"
#include "sql/mysqlConnection.hpp"

#include <stdexcept>

#include "date/rfc3339.hpp"

using anch::sql::MySQLResultSet;
using anch::sql::ResultSet;

namespace {

  /*! MySQL binary character set number */
  constexpr unsigned int BINARY_CHARSET = 63;

}


MySQLResultSet::MySQLResultSet(MYSQL* conn, MYSQL_RES* result) noexcept:
  ResultSet(),
  _conn(conn),
  _result(result),
  _row() {
  _columnNames.reserve(mysql_num_fields(_result));
  MYSQL_FIELD* field;
  while((field = mysql_fetch_field(_result))) {
    _columnNames.emplace_back(field->name);
  }
}

MySQLResultSet::~MySQLResultSet() noexcept {
  if(_result != NULL) {
    mysql_free_result(_result);
  }
}

anch::sql::Value
MySQLResultSet::getValue(std::size_t idx) {
  if(_row[idx] == NULL) {
    return anch::sql::Value();
  }
  const std::size_t length = mysql_fetch_lengths(_result)[idx];
  const MYSQL_FIELD* field = mysql_fetch_field_direct(_result, static_cast<unsigned int>(idx));
  switch(field->type) {
  case MYSQL_TYPE_DATETIME:
  case MYSQL_TYPE_TIMESTAMP:
    // Points in time are UTC, as in prepared statements ; zero dates and dates out of range stay texts
    if(length >= 19) {
      std::string iso(_row[idx], length);
      iso[10] = 'T';
      iso += 'Z';
      try {
	return anch::date::rfc3339::parseDateTime(iso);
      } catch(const std::invalid_argument&) {
	// Text value
      }
    }
    break;
  case MYSQL_TYPE_TINY_BLOB:
  case MYSQL_TYPE_MEDIUM_BLOB:
  case MYSQL_TYPE_LONG_BLOB:
  case MYSQL_TYPE_BLOB:
  case MYSQL_TYPE_STRING:
  case MYSQL_TYPE_VAR_STRING:
  case MYSQL_TYPE_VARCHAR:
  case MYSQL_TYPE_BIT:
    if(field->charsetnr == BINARY_CHARSET) {
      const std::byte* data = reinterpret_cast<const std::byte*>(_row[idx]);
      return anch::sql::Bytes(data, data + length);
    }
    break;
  default:
    break;
  }
  return std::string(_row[idx], length); // binary values can contain '\0'
}


bool
MySQLResultSet::fetchNext() {
  _row = mysql_fetch_row(_result);
  if(_row == NULL && mysql_errno(_conn) != 0) { // end of rows or error
    throw anch::sql::mysql::error("Error while fetching MySQL row", mysql_errno(_conn), mysql_error(_conn));
  }
  return (_row != NULL);
}

const anch::date::DateFormatter&
MySQLResultSet::getTimestampFormatter() {
  return getDefaultTimestampFormatter();
}

#endif // ANCH_SQL_MYSQL

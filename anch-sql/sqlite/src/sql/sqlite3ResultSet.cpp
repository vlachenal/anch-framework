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
#ifdef ANCH_SQL_SQLITE3

#include "sql/detail/sqlite3ResultSet.hpp"
#include "sql/sqlite3Connection.hpp"
#include "date/rfc3339.hpp"

#include "sqlite3.h"

using anch::sql::SQLite3ResultSet;
using anch::sql::SqlException;


// Constructors +
SQLite3ResultSet::SQLite3ResultSet(sqlite3_stmt* stmt, bool prepared) noexcept:
  ResultSet(),
  _stmt(stmt),
  _prepared(prepared),
  _nbFields(-1) {
  // Nothing to do
}
// Constructors -

// Destructor +
SQLite3ResultSet::~SQLite3ResultSet() {
  if(_stmt != NULL && !_prepared) { // If prepared keep statement
    sqlite3_finalize(_stmt); // Do not check result because we do not care about it
  }
}
// Destructor -

// Methods +
anch::sql::Value
SQLite3ResultSet::getValue(std::size_t idx) {
  const int col = static_cast<int>(idx);
  switch(sqlite3_column_type(_stmt, col)) {
  case SQLITE_INTEGER:
    return static_cast<int64_t>(sqlite3_column_int64(_stmt, col));
  case SQLITE_FLOAT:
    return sqlite3_column_double(_stmt, col);
  case SQLITE_BLOB:
    {
      const std::byte* data = static_cast<const std::byte*>(sqlite3_column_blob(_stmt, col)); // before size
      const std::size_t size = static_cast<std::size_t>(sqlite3_column_bytes(_stmt, col));
      if(data == NULL) { // empty BLOB
	return anch::sql::Bytes();
      }
      return anch::sql::Bytes(data, data + size);
    }
  case SQLITE_TEXT:
    {
      const unsigned char* data = sqlite3_column_text(_stmt, col);
      if(data == NULL) { // out of memory
	throw anch::sql::sqlite::error("Error while reading column " + std::to_string(idx), sqlite3_db_handle(_stmt), SQLITE_NOMEM);
      }
      return std::string(reinterpret_cast<const char*>(data), static_cast<std::size_t>(sqlite3_column_bytes(_stmt, col)));
    }
  default: // SQLITE_NULL
    return anch::sql::Value();
  }
}

bool
SQLite3ResultSet::readString(std::size_t idx, std::string& out) {
  const int col = static_cast<int>(idx);
  switch(sqlite3_column_type(_stmt, col)) {
  case SQLITE_NULL:
    return true;
  case SQLITE_TEXT:
    {
      const unsigned char* data = sqlite3_column_text(_stmt, col);
      if(data == NULL) { // out of memory
	throw anch::sql::sqlite::error("Error while reading column " + std::to_string(idx), sqlite3_db_handle(_stmt), SQLITE_NOMEM);
      }
      out.assign(reinterpret_cast<const char*>(data), static_cast<std::size_t>(sqlite3_column_bytes(_stmt, col)));
      return false;
    }
  default: // numbers and BLOB: converted from their value
    return ResultSet::readString(idx, out);
  }
}

bool
SQLite3ResultSet::fetchNext() {
  int res = sqlite3_step(_stmt);
  if(res != SQLITE_ROW && res != SQLITE_DONE) {
    throw anch::sql::sqlite::error("Error while fetching row", sqlite3_db_handle(_stmt), res);
  }
  bool hasMore = (res == SQLITE_ROW);
  if(hasMore && _columnNames.empty()) {
    _nbFields = sqlite3_column_count(_stmt);
    _columnNames.reserve(static_cast<std::size_t>(_nbFields));
    for(int i = 0 ; i < _nbFields ; ++i) {
      const char* name = sqlite3_column_name(_stmt, i);
      if(name == NULL) { // out of memory
	_columnNames.clear();
	throw anch::sql::sqlite::error("Error while reading columns names", sqlite3_db_handle(_stmt), SQLITE_NOMEM);
      }
      _columnNames.emplace_back(name);
    }
  }
  return hasMore;
}

anch::date::DateTime
SQLite3ResultSet::parseTimestamp(const std::string& text) {
  const bool space = text.size() > 10 && text[10] == ' ';
  const bool utc = text.size() >= 19 && text.find_first_not_of("0123456789.", 19) == std::string::npos; // no offset
  if(!space && !utc) {
    return anch::date::rfc3339::parseDateTime(text);
  }
  std::string iso(text);
  if(space) {
    iso[10] = 'T';
  }
  if(utc) {
    iso += 'Z';
  }
  return anch::date::rfc3339::parseDateTime(iso);
}

const anch::date::DateFormatter&
SQLite3ResultSet::getTimestampFormatter() {
  return getDefaultTimestampFormatter();
}
// Methods -

#endif // ANCH_SQL_SQLITE3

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

#include "sql/sqlite3PreparedStatement.hpp"
#include "sql/sqlite3ResultSet.hpp"
#include "sql/sqlite3Connection.hpp"

#include <cstdio>
#include <limits>
#include <sstream>
#include <variant>

#include "sqlite3.h"

using anch::sql::PreparedStatement;
using anch::sql::SQLite3PreparedStatement;
using anch::sql::SQLite3ResultSet;
using anch::sql::SqlException;
using anch::sql::ResultSet;

std::atomic<std::uint64_t> SQLite3PreparedStatement::_counter(0);

// Constructors +
SQLite3PreparedStatement::SQLite3PreparedStatement(sqlite3* dbCon, const std::string& query): PreparedStatement(), _conn(dbCon), _stmt() {
  const std::string liteQuery = parse(query, anch::sql::SqlSyntax::SQLITE, anch::sql::ParameterStyle::NUMBERED); // ':name' -> ?n
  doPrepare(liteQuery);
}

void
SQLite3PreparedStatement::doPrepare(const std::string& query) {
  sqlite3_stmt* stmt = NULL;
  int res = sqlite3_prepare_v2(_conn, query.data(), static_cast<int>(query.size()), &stmt, NULL);
  if(res != SQLITE_OK) {
    throw anch::sql::sqlite::error("Error while preparing statement " + query, _conn, res);
  }
  if(static_cast<std::size_t>(sqlite3_bind_parameter_count(stmt)) != getBindingCount()) { // counted by SQLite parser
    const std::string count = std::to_string(sqlite3_bind_parameter_count(stmt));
    sqlite3_finalize(stmt);
    throw SqlException("SQLite statement has " + count + " parameters instead of " + std::to_string(getBindingCount()) + ": " + query, true);
  }
  if(_stmt != NULL) { // previous query (bound lists have changed the query)
    sqlite3_finalize(_stmt);
  }
  _stmt = stmt;
}
// Constructors -

// Destructor +
SQLite3PreparedStatement::~SQLite3PreparedStatement() noexcept {
  if(_stmt != NULL) {
    sqlite3_finalize(_stmt);
  }
}
// Destructor -

// Functions +
/*!
 * SQLite text of a point in time: ISO 8601 in UTC with microseconds ( \c YYYY-MM-DDTHH:MM:SS.ffffffZ ), fixed size
 * to be ordered as text and understood by SQLite date functions
 *
 * \param date the point in time
 *
 * \return the text
 */
static std::string
toSqliteText(const anch::date::DateTime& date) {
  const anch::date::DateFields fields = date.fields(anch::date::Zone::UTC);
  char buffer[32];
  const int size = std::snprintf(buffer, sizeof(buffer), "%04d-%02u-%02uT%02u:%02u:%02u.%03u%03uZ", static_cast<int>(fields.year),
				 static_cast<unsigned>(fields.month), static_cast<unsigned>(fields.day), static_cast<unsigned>(fields.hour),
				 static_cast<unsigned>(fields.minute), static_cast<unsigned>(fields.second),
				 static_cast<unsigned>(fields.millisecond), static_cast<unsigned>(fields.microsecond));
  return std::string(buffer, static_cast<std::size_t>(size));
}

/*!
 * Bind a text parameter
 *
 * \param stmt the prepared statement
 * \param idx the parameter index (from 1)
 * \param text the text
 *
 * \return the SQLite result code
 */
static int
bindText(sqlite3_stmt* stmt, int idx, const std::string& text) {
  return sqlite3_bind_text64(stmt, idx, text.data(), text.size(), SQLITE_TRANSIENT, SQLITE_UTF8);
}

/*!
 * Bind a parameter with its SQLite type: \c INTEGER (integers, booleans), \c REAL , \c TEXT (strings, dates,
 * UUID, unsigned integers out of \c INTEGER range), \c BLOB or \c NULL
 *
 * \param stmt the prepared statement
 * \param idx the parameter index (from 1)
 * \param value the value
 *
 * \return the SQLite result code
 */
static int
bindValue(sqlite3_stmt* stmt, int idx, const anch::sql::Value& value) {
  return std::visit([stmt, idx, &value](const auto& val) -> int {
    using T = std::decay_t<decltype(val)>;
    if constexpr(std::is_same_v<T, std::monostate>) {
      return sqlite3_bind_null(stmt, idx);
    } else if constexpr(std::is_same_v<T, bool>) {
      return sqlite3_bind_int64(stmt, idx, val ? 1 : 0);
    } else if constexpr(std::is_same_v<T, int64_t>) {
      return sqlite3_bind_int64(stmt, idx, val);
    } else if constexpr(std::is_same_v<T, uint64_t>) {
      if(val <= static_cast<uint64_t>(std::numeric_limits<int64_t>::max())) {
	return sqlite3_bind_int64(stmt, idx, static_cast<int64_t>(val));
      }
      return bindText(stmt, idx, std::to_string(val)); // exact in columns without INTEGER affinity
    } else if constexpr(std::is_same_v<T, double>) {
      return sqlite3_bind_double(stmt, idx, val);
    } else if constexpr(std::is_same_v<T, std::string>) {
      return bindText(stmt, idx, val);
    } else if constexpr(std::is_same_v<T, anch::sql::Bytes>) {
      if(val.empty()) {
	return sqlite3_bind_zeroblob64(stmt, idx, 0); // a NULL pointer would bind NULL
      }
      return sqlite3_bind_blob64(stmt, idx, val.data(), val.size(), SQLITE_TRANSIENT);
    } else if constexpr(std::is_same_v<T, anch::date::DateTime>) {
      return bindText(stmt, idx, toSqliteText(val));
    } else {
      return bindText(stmt, idx, *anch::sql::toText(value)); // dates, times and UUID
    }
  }, value);
}

/*!
 * Bind prepared statement parameters
 *
 * \param conn the SQLite3 connection
 * \param stmt the prepared statement
 * \param statement the statement ( \c ?n values)
 *
 * \throw SqlException any error
 */
static void
bindParams(sqlite3* conn, sqlite3_stmt* stmt, const SQLite3PreparedStatement& statement) {
  sqlite3_reset(stmt);
  sqlite3_clear_bindings(stmt);
  for(std::size_t i = 0 ; i < statement.getBindingCount() ; ++i) {
    int idx = static_cast<int>(i + 1);
    int res = bindValue(stmt, idx, statement.getBindingValue(i));
    if(res != SQLITE_OK) {
      throw anch::sql::sqlite::error("Error while binding parameter " + std::to_string(idx), conn, res);
    }
  }
}
// Functions -

// Methods +
ResultSet*
SQLite3PreparedStatement::doExecuteQuery() {
  bindParams(_conn, _stmt, *this);
  return new SQLite3ResultSet(_stmt, true);
}

uint64_t
SQLite3PreparedStatement::doExecuteUpdate() {
  bindParams(_conn, _stmt, *this);
  int res = SQLITE_ROW;
  while((res = sqlite3_step(_stmt)) == SQLITE_ROW) {
    // Ignore rows
  }
  if(res != SQLITE_DONE) { // constraint violation, busy database, ...
    SqlException error = anch::sql::sqlite::error("Error while executing prepared statement", _conn, res);
    sqlite3_reset(_stmt);
    throw error;
  }
  sqlite3_reset(_stmt);
  return static_cast<uint64_t>(sqlite3_changes64(_conn));
}
// Methods -

#endif // ANCH_SQL_SQLITE3

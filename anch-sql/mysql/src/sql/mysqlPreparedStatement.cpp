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

//#include "mysql.h"
#include "errmsg.h"

#include "sql/mysqlPreparedStatement.hpp"

#include <sstream>
#include <cstring>
#include <variant>

#include "sql/mysqlPreparedStatementResultSet.hpp"
#include "sql/mysqlConnection.hpp"

using anch::sql::PreparedStatement;
using anch::sql::MySQLPreparedStatement;
using anch::sql::MySQLPreparedStatementResultSet;
using anch::sql::SqlException;
using anch::sql::ResultSet;

std::atomic<std::uint64_t> MySQLPreparedStatement::_counter(0);

// Constructors +
MySQLPreparedStatement::MySQLPreparedStatement(MYSQL* dbCon, const std::string& query): PreparedStatement() {
  const std::string myQuery = parse(query, anch::sql::SqlSyntax::MYSQL, anch::sql::ParameterStyle::POSITIONAL); // ':name' -> '?'
  _stmt = mysql_stmt_init(dbCon);
  if(_stmt == NULL) {
    throw SqlException("MySQL out of memory", false);
  }
  try {
    doPrepare(myQuery);
  } catch(...) {
    mysql_stmt_close(_stmt);
    throw;
  }
}

void
MySQLPreparedStatement::doPrepare(const std::string& query) {
  if(mysql_stmt_prepare(_stmt, query.data(), query.length()) != 0) {
    throw anch::sql::mysql::error("Fail to prepare MySQL statement " + query, mysql_stmt_errno(_stmt), mysql_stmt_error(_stmt));
  }
  if(mysql_stmt_param_count(_stmt) != getBindingCount()) { // counted by MySQL server
    throw SqlException("MySQL statement has " + std::to_string(mysql_stmt_param_count(_stmt)) + " parameters instead of "
		       + std::to_string(getBindingCount()) + ": " + query, true);
  }
}
// Constructors -

// Destructor +
MySQLPreparedStatement::~MySQLPreparedStatement() noexcept {
  mysql_stmt_close(_stmt);
}
// Destructor -

// Functions +
namespace {

  /*! Storage of a parameter value which is not given by the statement */
  struct ParamBuffer {
    /*! Booleans ( \c MYSQL_TYPE_TINY ) */
    signed char flag = 0;

    /*! Dates, times and points in time */
    MYSQL_TIME time{};

    /*! Texts of other values ( \c anch::date::OffsetTime , \c anch::UUID , ...) */
    std::string text;
  };

  /*! Empty binary value (not a \c NULL pointer) */
  char EMPTY[1] = {0};

  /*!
   * Bind a text parameter
   *
   * \param bind the MySQL binding
   * \param data the text or binary value (kept until execution)
   * \param size the value size
   * \param type the MySQL type ( \c MYSQL_TYPE_STRING or \c MYSQL_TYPE_BLOB )
   */
  void
  bindText(MYSQL_BIND& bind, const char* data, std::size_t size, enum_field_types type) {
    bind.buffer_type = type;
    bind.buffer = size == 0 ? EMPTY : const_cast<char*>(data);
    bind.buffer_length = size;
  }

  /*!
   * Bind a parameter with its MySQL type: \c LONGLONG (signed or unsigned), \c DOUBLE , \c TINY (booleans),
   * \c STRING , \c BLOB , \c DATE , \c TIME , \c DATETIME (UTC with microseconds) or \c NULL ; other values
   * ( \c anch::date::OffsetTime , \c anch::UUID , dates before year 0) are texts
   *
   * \param bind the MySQL binding
   * \param buffer the storage of values which are not given by the statement
   * \param value the value (kept until execution)
   */
  void
  bindValue(MYSQL_BIND& bind, ParamBuffer& buffer, const anch::sql::Value& value) {
    std::visit([&bind, &buffer, &value](const auto& val) {
      using T = std::decay_t<decltype(val)>;
      if constexpr(std::is_same_v<T, std::monostate>) {
	bind.buffer_type = MYSQL_TYPE_NULL;
      } else if constexpr(std::is_same_v<T, bool>) {
	buffer.flag = val ? 1 : 0;
	bind.buffer_type = MYSQL_TYPE_TINY;
	bind.buffer = &buffer.flag;
      } else if constexpr(std::is_same_v<T, int64_t> || std::is_same_v<T, uint64_t>) {
	bind.buffer_type = MYSQL_TYPE_LONGLONG;
	bind.buffer = const_cast<T*>(&val);
	bind.is_unsigned = std::is_same_v<T, uint64_t> ? 1 : 0;
      } else if constexpr(std::is_same_v<T, double>) {
	bind.buffer_type = MYSQL_TYPE_DOUBLE;
	bind.buffer = const_cast<double*>(&val);
      } else if constexpr(std::is_same_v<T, std::string>) {
	bindText(bind, val.data(), val.size(), MYSQL_TYPE_STRING);
      } else if constexpr(std::is_same_v<T, anch::sql::Bytes>) {
	bindText(bind, reinterpret_cast<const char*>(val.data()), val.size(), MYSQL_TYPE_BLOB);
      } else if constexpr(std::is_same_v<T, anch::date::Date>) {
	if(val.year() < 0) {
	  buffer.text = *anch::sql::toText(value);
	  bindText(bind, buffer.text.data(), buffer.text.size(), MYSQL_TYPE_STRING);
	  return;
	}
	buffer.time.year = static_cast<unsigned int>(val.year());
	buffer.time.month = val.month();
	buffer.time.day = val.day();
	buffer.time.time_type = MYSQL_TIMESTAMP_DATE;
	bind.buffer_type = MYSQL_TYPE_DATE;
	bind.buffer = &buffer.time;
      } else if constexpr(std::is_same_v<T, anch::date::Time>) {
	buffer.time.hour = val.hour();
	buffer.time.minute = val.minute();
	buffer.time.second = val.second();
	buffer.time.second_part = val.nanosecond() / 1000;
	buffer.time.time_type = MYSQL_TIMESTAMP_TIME;
	bind.buffer_type = MYSQL_TYPE_TIME;
	bind.buffer = &buffer.time;
      } else if constexpr(std::is_same_v<T, anch::date::DateTime>) {
	const anch::date::DateFields fields = val.fields(anch::date::Zone::UTC);
	buffer.time.year = static_cast<unsigned int>(fields.year); // DateTime years: 1678 to 2261
	buffer.time.month = fields.month;
	buffer.time.day = fields.day;
	buffer.time.hour = fields.hour;
	buffer.time.minute = fields.minute;
	buffer.time.second = fields.second;
	buffer.time.second_part = static_cast<unsigned long>(fields.millisecond) * 1000 + fields.microsecond;
	buffer.time.time_type = MYSQL_TIMESTAMP_DATETIME;
	bind.buffer_type = MYSQL_TYPE_DATETIME;
	bind.buffer = &buffer.time;
      } else {
	buffer.text = *anch::sql::toText(value);
	bindText(bind, buffer.text.data(), buffer.text.size(), MYSQL_TYPE_STRING);
      }
    }, value);
  }

}

/*!
 * Bind prepared statement parameters and send query to server
 *
 * \param stmt the MySQL prepared statement
 * \param statement the statement (each '?' of a name points to the same value: no copy)
 *
 * \throw SqlException any error
 */
static void
bindParamsAndSend(MYSQL_STMT* stmt, const MySQLPreparedStatement& statement) {
  std::vector<MYSQL_BIND> binds(statement.getBindingCount()); // value initialized (zeros) ; empty without parameter
  std::vector<ParamBuffer> buffers(binds.size()); // kept until execution (not resized: bindings point to them)
  for(std::size_t i = 0 ; i < binds.size() ; ++i) {
    bindValue(binds[i], buffers[i], statement.getBindingValue(i));
  }
  if(!binds.empty() && mysql_stmt_bind_param(stmt, binds.data()) != 0) {
    throw anch::sql::mysql::error("Fail to bind MySQL statement parameters", mysql_stmt_errno(stmt), mysql_stmt_error(stmt));
  }
  if(mysql_stmt_execute(stmt) != 0) {
    throw anch::sql::mysql::error("Fail to execute MySQL statement", mysql_stmt_errno(stmt), mysql_stmt_error(stmt));
  }
}
// Functions -

// Methods +
ResultSet*
MySQLPreparedStatement::doExecuteQuery() {
  bindParamsAndSend(_stmt, *this);
  return new MySQLPreparedStatementResultSet(_stmt);
}

uint64_t
MySQLPreparedStatement::doExecuteUpdate() {
  bindParamsAndSend(_stmt, *this);
  return static_cast<uint64_t>(mysql_stmt_affected_rows(_stmt));
}
// Methods -

#endif // ANCH_SQL_MYSQL

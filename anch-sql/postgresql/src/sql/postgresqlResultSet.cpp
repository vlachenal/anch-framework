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
#ifdef ANCH_SQL_POSTGRESQL

#include "sql/detail/postgresqlResultSet.hpp"
#include "sql/postgresqlConnection.hpp"
#include "sql/detail/postgresqlTypes.hpp"
#include "sql/detail/postgresqlPipeline.hpp"

#include <stdexcept>

#include "libpq-fe.h"

using anch::sql::PostgreSQLResultSet;
using anch::sql::ResultSet;
using anch::sql::SqlException;


// Constructors +
PostgreSQLResultSet::PostgreSQLResultSet(PGconn* conn, bool last) noexcept:
  ResultSet(),
  _conn(conn),
  _result(NULL),
  _currentRow(-1),
  _nbRows(-1),
  _nbFields(-1),
  _ended(false),
  _last(last) {
  // Nothing to do
}
// Constructors -

// Destructor +
PostgreSQLResultSet::~PostgreSQLResultSet() noexcept {
  if(_result != NULL) {
    PQclear(_result);
  }
  if(!_ended) { // results not read: the connection can not be used until the last one has been read
    while((_result = PQgetResult(_conn)) != NULL) {
      PQclear(_result);
    }
    endPipeline();
  }
}
// Destructor -

// Methods +
anch::sql::Value
PostgreSQLResultSet::getValue(std::size_t idx) {
  const int col = static_cast<int>(idx);
  if(PQgetisnull(_result, _currentRow, col)) {
    return anch::sql::Value();
  }
  const char* data = PQgetvalue(_result, _currentRow, col);
  const std::size_t size = static_cast<std::size_t>(PQgetlength(_result, _currentRow, col));
  if(PQfformat(_result, col) == 0) {
    return anch::sql::postgresql::decodeText(PQftype(_result, col), data, size);
  }
  try {
    return anch::sql::postgresql::decode(PQftype(_result, col), data, size);
  } catch(const std::invalid_argument& e) {
    throw SqlException(std::string("Invalid PostgreSQL value of column ") + PQfname(_result, col) + ": " + e.what(), true);
  }
}

bool
PostgreSQLResultSet::readString(std::size_t idx, std::string& out) {
  const int col = static_cast<int>(idx);
  if(PQgetisnull(_result, _currentRow, col)) {
    return true;
  }
  const Oid type = PQftype(_result, col);
  const char* data = PQgetvalue(_result, _currentRow, col);
  const std::size_t size = static_cast<std::size_t>(PQgetlength(_result, _currentRow, col));
  if(anch::sql::postgresql::isText(type) || (type == anch::sql::postgresql::UUID_OID && PQfformat(_result, col) == 0)) {
    out.assign(data, size); // same bytes in text and binary formats, UUID text as written by PostgreSQL
    return false;
  }
  if(type == anch::sql::postgresql::UUID_OID && size == 16) {
    out.resize(anch::sql::postgresql::UUID_TEXT_SIZE);
    anch::sql::postgresql::formatUuid(data, out.data());
    return false;
  }
  return ResultSet::readString(idx, out);
}

void
PostgreSQLResultSet::endPipeline() noexcept {
  if(_last) {
    anch::sql::postgresql::endPipeline(_conn);
  }
}

bool
PostgreSQLResultSet::fetchNext() {
  bool hasMore = false;
  if(_currentRow + 1 < _nbRows) {
    ++_currentRow;
    hasMore = true;

  } else {
    if(_result != NULL) {
      PQclear(_result);
      _result = NULL;
    }
    if(!_ended) {
      _result = PQgetResult(_conn);
    }
    hasMore = (_result != NULL);
    if(!hasMore && !_ended) { // every result has been read
      _ended = true;
      endPipeline();
    }
    if(hasMore) {
      ExecStatusType status = PQresultStatus(_result);
      if(status != PGRES_TUPLES_OK && status != PGRES_SINGLE_TUPLE && status != PGRES_COMMAND_OK) {
	PGresult* error = _result;
	_result = NULL;
	PGresult* next = NULL;
	while((next = PQgetResult(_conn)) != NULL) { // connection can not be used until the last result has been read
	  PQclear(next);
	}
	_ended = true;
	endPipeline();
	if(anch::sql::postgresql::invalidatesStatement(error)) {
	  invalidateStatement();
	}
	throw anch::sql::postgresql::error("Error while fetching PostgreSQL result", _conn, error);
      }
      _currentRow = 0;
      _nbRows = PQntuples(_result);
      hasMore = (_nbRows > 0);
      if(hasMore && _columnNames.empty()) {
	_nbFields = PQnfields(_result);
	_columnNames.reserve(static_cast<std::size_t>(_nbFields));
	for(int i = 0 ; i < _nbFields ; ++i) {
	  _columnNames.emplace_back(PQfname(_result, i));
	}
      }
    }
  }
  return hasMore;
}

std::optional<std::size_t>
PostgreSQLResultSet::rowCount() const noexcept {
  if(_nbRows < 0) { // no result read yet
    return std::nullopt;
  }
  return static_cast<std::size_t>(_nbRows);
}

const anch::date::DateFormatter&
PostgreSQLResultSet::getTimestampFormatter() {
  return getDefaultTimestampFormatter();
}
// Methods -

#endif // ANCH_SQL_POSTGRESQL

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

#include "sql/detail/postgresqlPreparedStatement.hpp"
#include "sql/detail/postgresqlResultSet.hpp"
#include "sql/postgresqlConnection.hpp"
#include "sql/placeholders.hpp"
#include "sql/detail/postgresqlTypes.hpp"
#include "sql/detail/postgresqlPipeline.hpp"

#include <sstream>
#include <string_view>
#include <variant>

#include "libpq-fe.h"


using anch::sql::PreparedStatement;
using anch::sql::PostgreSQLPreparedStatement;
using anch::sql::PostgreSQLResultSet;
using anch::sql::SqlException;
using anch::sql::ResultSet;

std::atomic<std::uint64_t> PostgreSQLPreparedStatement::_counter(0);

// Constructors +
PostgreSQLPreparedStatement::PostgreSQLPreparedStatement(PostgreSQLConnection& connection, const std::string& query):
  PreparedStatement(),
  _conn(connection._conn),
  _session(connection),
  _stmtId(),
  _paramTypes(),
  _binaryResult(false),
  _sentValues(),
  _sentLengths(),
  _sentFormats(),
  _encoded() {
  // PostgreSQL uses numbered parameters: ':name' -> $n, repeated for each use of a name
  doPrepare(parse(query, anch::sql::SqlSyntax::POSTGRESQL, anch::sql::ParameterStyle::DOLLAR));
}
// Constructors -

// Destructor +
PostgreSQLPreparedStatement::~PostgreSQLPreparedStatement() noexcept {
  // Server side statement is deallocated with the session (connection may already be closed here)
}
// Destructor -

// Functions +
/*!
 * Deallocate statement on the server side (best effort: the statement is deallocated with the session)
 *
 * \param conn the PostgreSQL connection
 * \param stmtId the prepared statement identifier
 */
static void
closeStatement(PGconn* conn, const std::string& stmtId) noexcept {
#ifdef LIBPQ_HAS_CLOSE_PREPARED
  PQclear(PQclosePrepared(conn, stmtId.data()));
#else
  if(PQtransactionStatus(conn) != PQTRANS_IDLE && PQtransactionStatus(conn) != PQTRANS_INTRANS) {
    return; // aborted transaction or connection busy: DEALLOCATE would fail
  }
  try {
    PQclear(PQexec(conn, ("DEALLOCATE " + stmtId).data())); // identifier is generated: no quoting needed
  } catch(...) {
    // Statement is deallocated with the session
  }
#endif
}

// Functions -

// Methods +
void
PostgreSQLPreparedStatement::bindParamsAndSend() {
  const std::size_t count = getBindingCount();
  _sentValues.assign(count, NULL); // arrays reused: no allocation once they have their size
  _sentLengths.assign(count, 0);
  _sentFormats.assign(count, 0);
  _encoded.resize(count);
  for(std::size_t i = 0 ; i < count ; ++i) {
    const anch::sql::Value& value = getBindingValue(i);
    if(anch::sql::isNull(value)) {
      continue;
    }
    std::string_view data;
    if(const std::string* text = std::get_if<std::string>(&value) ; text != NULL) {
      data = *text;
    } else if(const anch::sql::Bytes* bytes = std::get_if<anch::sql::Bytes>(&value) ; bytes != NULL) {
      data = std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()); // bytea: raw bytes
      _sentFormats[i] = 1;
    } else if(i < _paramTypes.size() && anch::sql::postgresql::encode(value, _paramTypes[i], _encoded[i])) {
      data = _encoded[i];
      _sentFormats[i] = 1;
    } else {
      _encoded[i] = *anch::sql::toText(value);
      data = _encoded[i];
    }
    _sentValues[i] = data.empty() ? "" : data.data(); // a NULL pointer is a NULL value ; texts end with '\0'
    _sentLengths[i] = static_cast<int>(data.size());
  }
  if(PQsendQueryPrepared(_conn, _stmtId.data(), static_cast<int>(count), _sentValues.data(), _sentLengths.data(), _sentFormats.data(),
			 _binaryResult ? 1 : 0) == 0) {
    throw anch::sql::postgresql::error("Fail to execute PostgreSQL statement", _conn);
  }
}

ResultSet*
PostgreSQLPreparedStatement::doExecuteQuery() {
  if(!_session._beginQueued) {
    anch::sql::postgresql::checkIdle(_conn);
    bindParamsAndSend();
    return new PostgreSQLResultSet(_conn);
  }
  // The transaction begins with this statement: START TRANSACTION is sent with it +
  anch::sql::postgresql::Pipeline pipeline(_conn);
  pipeline.command("START TRANSACTION");
  _session._beginQueued = false;
  bindParamsAndSend();
  pipeline.sent();
  pipeline.readCommand("Unable to start transaction");
  ResultSet* res = new PostgreSQLResultSet(_conn);
  pipeline.handOver(); // the result set ends the pipeline after the results of the query
  return res;
  // The transaction begins with this statement: START TRANSACTION is sent with it -
}

uint64_t
PostgreSQLPreparedStatement::doExecuteUpdate() {
  if(_session._beginQueued) { // the transaction begins with this statement: START TRANSACTION is sent with it
    anch::sql::postgresql::Pipeline pipeline(_conn);
    pipeline.command("START TRANSACTION");
    _session._beginQueued = false;
    bindParamsAndSend();
    pipeline.sent();
    PGresult* error = NULL;
    const uint64_t nbRows = pipeline.finish(error);
    if(error != NULL) {
      raiseError(error);
    }
    return nbRows;
  }
  anch::sql::postgresql::checkIdle(_conn);
  bindParamsAndSend();
  // Read every result (the connection can not be used until the last one has been read) +
  PGresult* res = PQgetResult(_conn);
  PGresult* next = NULL;
  while((next = PQgetResult(_conn)) != NULL) { // should not happen for a single command
    PQclear(next);
  }
  // Read every result (the connection can not be used until the last one has been read) -
  ExecStatusType status = PQresultStatus(res);
  if(status != PGRES_COMMAND_OK && status != PGRES_TUPLES_OK) {
    raiseError(res);
  }
  uint64_t nbRows = anch::sql::postgresql::affectedRows(res);
  PQclear(res);
  return nbRows;
}

void
PostgreSQLPreparedStatement::raiseError(PGresult* error) {
  if(anch::sql::postgresql::invalidatesStatement(error)) {
    invalidate();
  }
  throw anch::sql::postgresql::error("Error while executing PostgreSQL command", _conn, error);
}

void
PostgreSQLPreparedStatement::deallocate() noexcept {
  closeStatement(_conn, _stmtId);
}

void
PostgreSQLPreparedStatement::doPrepare(const std::string& query) {
  // A new statement replaces the previous one (bound lists have changed the query)
  std::string stmtId = "anch_stmt_" + std::to_string(_counter.fetch_add(1));
  PGresult* res = PQprepare(_conn, stmtId.data(), query.data(), 0, NULL); // parameter types are inferred
  if(PQresultStatus(res) != PGRES_COMMAND_OK) {
    throw anch::sql::postgresql::error("Fail to prepare PostgreSQL statement " + query, _conn, res);
  }
  PQclear(res);
  // Types of parameters and columns: binary format when every column can be decoded
  res = PQdescribePrepared(_conn, stmtId.data());
  if(PQresultStatus(res) != PGRES_COMMAND_OK) {
    closeStatement(_conn, stmtId);
    throw anch::sql::postgresql::error("Fail to describe PostgreSQL statement " + query, _conn, res);
  }
  std::vector<unsigned int> types(static_cast<std::size_t>(PQnparams(res)));
  for(std::size_t i = 0 ; i < types.size() ; ++i) {
    types[i] = PQparamtype(res, static_cast<int>(i));
  }
  bool binary = true;
  for(int i = 0 ; i < PQnfields(res) ; ++i) {
    binary = binary && anch::sql::postgresql::isDecodable(PQftype(res, i));
  }
  PQclear(res);
  if(!_stmtId.empty()) {
    closeStatement(_conn, _stmtId);
  }
  _stmtId = std::move(stmtId);
  _paramTypes = std::move(types);
  _binaryResult = binary;
}
// Methods -

#endif // ANCH_SQL_POSTGRESQL

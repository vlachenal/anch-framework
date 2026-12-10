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

#include "sql/postgresqlPreparedStatement.hpp"
#include "sql/postgresqlResultSet.hpp"
#include "sql/postgresqlConnection.hpp"
#include "sql/placeholders.hpp"
#include "postgresqlTypes.hpp"

#include <sstream>

#include "libpq-fe.h"


using anch::sql::PreparedStatement;
using anch::sql::PostgreSQLPreparedStatement;
using anch::sql::PostgreSQLResultSet;
using anch::sql::SqlException;
using anch::sql::ResultSet;

std::atomic<std::uint64_t> PostgreSQLPreparedStatement::_counter(0);

// Constructors +
PostgreSQLPreparedStatement::PostgreSQLPreparedStatement(PGconn* dbCon, const std::string& query):
  PreparedStatement(),
  _conn(dbCon),
  _stmtId(),
  _paramTypes(),
  _binaryResult(false) {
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

/*!
 * Bind prepared statement parameters and send query to server: values are encoded in binary format for the types
 * inferred by the server, other values are sent as text
 *
 * \param conn the PostgreSQL connection
 * \param stmtId the prepared statement identifier
 * \param statement the statement ( \c $n values)
 * \param types the parameters types
 * \param binaryResult \c true to ask the result in binary format
 *
 * \throw SqlException any error
 */
static void
bindParamsAndSend(PGconn* conn, const std::string& stmtId, const PostgreSQLPreparedStatement& statement, const std::vector<unsigned int>& types,
		  bool binaryResult) {
  std::vector<const char*> values(statement.getBindingCount(), NULL);
  std::vector<int> lengths(values.size(), 0);
  std::vector<int> formats(values.size(), 0);
  std::vector<std::string> encoded(values.size()); // kept until sending
  for(std::size_t i = 0 ; i < values.size() ; ++i) {
    const anch::sql::Value& value = statement.getBindingValue(i);
    if(anch::sql::isNull(value)) {
      continue;
    }
    std::optional<std::string> binary = i < types.size() ? anch::sql::postgresql::encode(value, types[i]) : std::nullopt;
    if(binary.has_value()) {
      encoded[i] = std::move(*binary);
      formats[i] = 1;
    } else {
      encoded[i] = *anch::sql::toText(value);
    }
    values[i] = encoded[i].data();
    lengths[i] = static_cast<int>(encoded[i].size());
  }
  if(PQsendQueryPrepared(conn, stmtId.data(), static_cast<int>(values.size()), values.data(), lengths.data(), formats.data(),
			 binaryResult ? 1 : 0) == 0) {
    throw anch::sql::postgresql::error("Fail to execute PostgreSQL statement", conn);
  }
}
// Functions -

// Methods +
ResultSet*
PostgreSQLPreparedStatement::doExecuteQuery() {
  bindParamsAndSend(_conn, _stmtId, *this, _paramTypes, _binaryResult);
  return new PostgreSQLResultSet(_conn);
}

uint64_t
PostgreSQLPreparedStatement::doExecuteUpdate() {
  bindParamsAndSend(_conn, _stmtId, *this, _paramTypes, _binaryResult);
  // Read every result (the connection can not be used until the last one has been read) +
  PGresult* res = PQgetResult(_conn);
  PGresult* next = NULL;
  while((next = PQgetResult(_conn)) != NULL) { // should not happen for a single command
    PQclear(next);
  }
  // Read every result (the connection can not be used until the last one has been read) -
  ExecStatusType status = PQresultStatus(res);
  if(status != PGRES_COMMAND_OK && status != PGRES_TUPLES_OK) {
    if(anch::sql::postgresql::invalidatesStatement(res)) {
      invalidate();
    }
    throw anch::sql::postgresql::error("Error while executing PostgreSQL command", _conn, res);
  }
  uint64_t nbRows = anch::sql::postgresql::affectedRows(res);
  PQclear(res);
  return nbRows;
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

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

#include "sql/postgresqlConnection.hpp"
#include "sql/detail/postgresqlResultSet.hpp"
#include "sql/detail/postgresqlPreparedStatement.hpp"
#include "sql/detail/postgresqlPipeline.hpp"

#include <algorithm>
#include <charconv>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

#include "libpq-fe.h"


using anch::sql::Connection;
using anch::sql::PipelineQuery;
using anch::sql::SqlException;
using anch::sql::SqlConnectionConfiguration;
using anch::sql::PostgreSQLConnection;
using anch::sql::ResultSet;
using anch::sql::PostgreSQLResultSet;
using anch::sql::PreparedStatement;
using anch::sql::PostgreSQLPreparedStatement;


// Constructors +
PostgreSQLConnection::PostgreSQLConnection(const std::string& connStr):
  _conn(NULL),
  _beginQueued(false) {
  _conn = PQconnectdb(connStr.data());
  if(PQstatus(_conn) != CONNECTION_OK) {
    _valid = false;
    std::ostringstream msg;
    msg << "Fail to connect PostgreSQL database: " << PQerrorMessage(_conn);
    PQfinish(_conn);
    throw SqlException(msg.str(), _valid);
  }
}

PostgreSQLConnection::PostgreSQLConnection(const SqlConnectionConfiguration& config):
  Connection(config.statementCacheSize),
  _conn(NULL),
  _beginQueued(false) {
  // Parameters are given one by one: values are used as they are, whatever characters they contain
  // (a connection URI would need them to be percent-encoded)
  const std::string port = config.port > 0 ? std::to_string(config.port) : std::string();
  std::vector<const char*> keywords;
  std::vector<const char*> values;
  auto add = [&keywords, &values](const char* keyword, const std::string& value) {
    if(!value.empty()) {
      keywords.push_back(keyword);
      values.push_back(value.data());
    }
  };
  add("host", config.hostname);
  add("port", port);
  add("dbname", config.database);
  add("user", config.user);
  if(!config.user.empty()) {
    add("password", config.password);
  }
  add("application_name", config.application);
  keywords.push_back("keepalives");
  values.push_back("1");
  keywords.push_back(NULL);
  values.push_back(NULL);
  _conn = PQconnectdbParams(keywords.data(), values.data(), 0); // dbname is not expanded as a connection string
  if(PQstatus(_conn) != CONNECTION_OK) {
    _valid = false;
    std::ostringstream msg;
    msg << "Fail to connect PostgreSQL database " << config.database
	<< ":" << config.port << " with user " << config.user << ": " << PQerrorMessage(_conn);
    PQfinish(_conn);
    throw SqlException(msg.str(), _valid);
  }
}
// Constructors -

// Destructor +
PostgreSQLConnection::~PostgreSQLConnection() noexcept {
  if(_conn != NULL) {
    release();
    PQfinish(_conn);
  }
}
// Destructor -

// Methods +
/*!
 * Build SQL exception from PostgreSQL error: it is fatal when connection is broken
 *
 * \param message the error context
 * \param conn the PostgreSQL connection
 * \param res the PostgreSQL result (its error message is used when not \c NULL ; it is cleared)
 *
 * \return the exception
 */
static SqlException
pgError(const std::string& message, PGconn* conn, PGresult* res = NULL) {
  std::ostringstream msg;
  msg << message << ": " << (res != NULL ? PQresultErrorMessage(res) : PQerrorMessage(conn));
  if(res != NULL) {
    PQclear(res);
  }
  return SqlException(msg.str(), PQstatus(conn) == CONNECTION_OK);
}

/*!
 * Execute command which does not return rows
 *
 * \param conn the PostgreSQL connection
 * \param command the command
 * \param context the error context
 *
 * \throw SqlException any error
 */
static void
execCommand(PGconn* conn, const char* command, const std::string& context) {
  PGresult* res = PQexec(conn, command);
  if(PQresultStatus(res) != PGRES_COMMAND_OK) { // PQresultStatus(NULL) is PGRES_FATAL_ERROR
    throw pgError(context, conn, res);
  }
  PQclear(res);
}

bool
PostgreSQLConnection::checkConnection() const noexcept {
  return _conn != NULL && PQstatus(_conn) == CONNECTION_OK;
}

void
PostgreSQLConnection::sendCommit() {
  if(_beginQueued) { // statement in error before being sent: the transaction has not begun
    _beginQueued = false;
    return;
  }
  execCommand(_conn, "COMMIT", "Unable to commit transaction");
}

void
PostgreSQLConnection::sendRollback() {
  // Transaction not sent (statement in error before being sent) or already ended (COMMIT in error, ...)
  if(_beginQueued || PQtransactionStatus(_conn) == PQTRANS_IDLE) {
    _beginQueued = false;
    return;
  }
  execCommand(_conn, "ROLLBACK", "Unable to rollback transaction");
}

void
PostgreSQLConnection::sendStartTransaction() {
  _beginQueued = true; // sent with the next statement
}

void
PostgreSQLConnection::sendQueuedBegin() {
  anch::sql::postgresql::checkIdle(_conn);
  if(_beginQueued) {
    execCommand(_conn, "START TRANSACTION", "Unable to start transaction");
    _beginQueued = false;
  }
}

ResultSet*
PostgreSQLConnection::executeQuery(const std::string& query) {
  sendQueuedBegin(); // a query string can hold several statements: it can not be sent in a pipeline
  if(PQsendQuery(_conn, query.data()) != 1) {
    throw pgError("Unable to execute query " + query, _conn);
  }
  return new PostgreSQLResultSet(_conn);
}

uint64_t
PostgreSQLConnection::executeUpdate(const std::string& query) {
  sendQueuedBegin(); // a query string can hold several statements: it can not be sent in a pipeline
  PGresult* res = PQexec(_conn, query.data());
  switch(PQresultStatus(res)) {
  case PGRES_COMMAND_OK:
  case PGRES_TUPLES_OK: // UPDATE ... RETURNING
    break;
  case PGRES_EMPTY_QUERY:
  case PGRES_COPY_OUT:
  case PGRES_COPY_IN:
  case PGRES_COPY_BOTH:
    PQclear(res);
    throw SqlException("Unexpected update query: " + query, PQstatus(_conn) == CONNECTION_OK);
  default:
    throw pgError("Unable to execute query " + query, _conn, res);
  }
  uint64_t nbRows = anch::sql::postgresql::affectedRows(res);
  PQclear(res);
  return nbRows;
}

PreparedStatement*
PostgreSQLConnection::makePrepared(const std::string& query) {
  return new PostgreSQLPreparedStatement(*this, query);
}

uint64_t
PostgreSQLConnection::executeBatch(PreparedStatement& stmt, const std::function<bool()>& next, bool commit) {
  PostgreSQLPreparedStatement& statement = static_cast<PostgreSQLPreparedStatement&>(stmt); // prepared by makePrepared
  uint64_t nbRows = 0;
  bool more = next();
  while(more) { // one pipeline ; an other one when a value changes the query (prepared again out of the pipeline)
    statement.prepareExecution();
    ensureBegun();
    anch::sql::postgresql::Pipeline pipeline(_conn);
    if(_beginQueued) { // the transaction begins with the batch
      pipeline.command("START TRANSACTION");
      _beginQueued = false;
    }
    for(;;) { // values sent without waiting for their results
      statement.bindParamsAndSend();
      pipeline.sent();
      more = next();
      if(!more || statement.reshapes()) {
	break;
      }
      statement.prepareExecution(); // parameters checked, same query
    }
    if(!more && commit) {
      pipeline.command("COMMIT");
    }
    PGresult* error = NULL;
    nbRows += pipeline.finish(error);
    if(error != NULL) {
      statement.raiseError(error);
    }
  }
  return nbRows;
}

void
PostgreSQLConnection::executePipeline(std::span<PipelineQuery* const> queries, bool commit) {
  anch::sql::postgresql::checkIdle(_conn);
  // Queries prepared, parameters bound and checked: this can not be done in a pipeline +
  std::vector<StatementHold> statements;
  statements.reserve(queries.size());
  bool shared = false;
  for(const PipelineQuery* query : queries) {
    PreparedStatement* stmt = NULL;
    for(std::size_t i = 0 ; i < statements.size() && stmt == NULL ; ++i) { // same query: same statement
      if(queries[i]->getQuery() == query->getQuery()) {
	PostgreSQLPreparedStatement& same = static_cast<PostgreSQLPreparedStatement&>(statements[i].get());
	query->bind(same);
	shared = true;
	stmt = same.reshapes() ? NULL : &same; // a list instead of a value changes the query
      }
    }
    if(stmt == NULL) {
      stmt = &prepareStatement(query->getQuery());
      query->bind(*stmt);
    }
    statements.emplace_back(*stmt);
    static_cast<PostgreSQLPreparedStatement*>(stmt)->prepareExecution();
  }
  // Queries prepared, parameters bound and checked: this can not be done in a pipeline -

  ensureBegun();
  const bool updates = std::ranges::all_of(queries, [](const PipelineQuery* query) { return query->isUpdate(); });
  try {
    anch::sql::postgresql::Pipeline pipeline(_conn);
    const bool begins = _beginQueued; // the transaction begins with the pipeline
    if(begins) {
      pipeline.command("START TRANSACTION");
      _beginQueued = false;
    }
    for(std::size_t i = 0 ; i < queries.size() ; ++i) {
      PostgreSQLPreparedStatement& stmt = static_cast<PostgreSQLPreparedStatement&>(statements[i].get());
      if(shared) { // parameters replaced by the ones of another query
	queries[i]->bind(stmt);
      }
      stmt.bindParamsAndSend();
      pipeline.sent();
    }
    if(commit && updates) {
      pipeline.command("COMMIT");
    }
    pipeline.sync();
    if(begins) {
      pipeline.readCommand("Unable to start transaction");
    }
    for(std::size_t i = 0 ; i < queries.size() ; ++i) { // after an error, ~Pipeline ignores the other results
      PostgreSQLPreparedStatement& stmt = static_cast<PostgreSQLPreparedStatement&>(statements[i].get());
      if(queries[i]->isUpdate()) {
	PGresult* error = NULL;
	const uint64_t nbRows = pipeline.readUpdate(error);
	if(error != NULL) {
	stmt.raiseError(error);
	}
	queries[i]->updated(nbRows);
      } else {
	ResultSet* res = new PostgreSQLResultSet(_conn, false);
	attach(*res, stmt);
	pipeline.leaveResults();
	queries[i]->read(res);
      }
    }
    if(commit && updates) {
      pipeline.readCommand("Unable to commit transaction");
    }
    PGresult* error = NULL;
    pipeline.finish(error); // every result has been read: no error of a query
    PQclear(error);
  } catch(const SqlException& e) {
    // The pipeline has been read until its end: a connection lost by the failing query is only known now
    if(e.isOK() && PQstatus(_conn) != CONNECTION_OK) {
      throw SqlException(e.what(), false);
    }
    throw;
  }
  if(commit && !updates) {
    sendCommit();
  }
}

uint64_t
anch::sql::postgresql::affectedRows(PGresult* res) noexcept {
  const char* tuples = PQcmdTuples(res); // empty for commands without row count
  uint64_t nbRows = 0;
  std::from_chars(tuples, tuples + std::strlen(tuples), nbRows);
  return nbRows;
}

SqlException
anch::sql::postgresql::error(const std::string& message, PGconn* conn, PGresult* res) {
  return pgError(message, conn, res);
}

bool
anch::sql::postgresql::invalidatesStatement(const PGresult* res) noexcept {
  const char* state = PQresultErrorField(res, PG_DIAG_SQLSTATE);
  return state != NULL && (std::strcmp(state, "0A000") == 0 || std::strcmp(state, "26000") == 0);
}
// Methods -

// C shared library definition +
/*!
 * C shared library connection maker
 *
 * \return the PostgreSQL connection
 */
// C linkage only gives an unmangled name: the function is loaded with dlsym by the C++ connection factory
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wreturn-type-c-linkage"
#endif
extern "C" ANCH_POSTGRESQL_EXPORT
std::shared_ptr<Connection>
anch_sql_create_shared_connection(const SqlConnectionConfiguration& config) {
  return std::make_shared<PostgreSQLConnection>(config);
}
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

/*!
 * C shared library connection maker
 *
 * \return the PostgreSQL connection
 */
extern "C" ANCH_POSTGRESQL_EXPORT
Connection*
anch_sql_create_connection(const SqlConnectionConfiguration& config) {
  return new PostgreSQLConnection(config);
}

/*!
 * C shared library PostgreSQL connection free
 *
 * \param conn the connection to free
 */
extern "C" ANCH_POSTGRESQL_EXPORT
void
anch_sql_delete_connection(PostgreSQLConnection* conn) {
  delete conn;
}
// C shared library definition -

#endif //ANCH_SQL_POSTGRESQL

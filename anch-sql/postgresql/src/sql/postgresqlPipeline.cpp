/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2026 Vincent Lachenal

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

#include "sql/detail/postgresqlPipeline.hpp"
#include "sql/postgresqlConnection.hpp"
#include "sql/sqlException.hpp"

using anch::sql::SqlException;
using anch::sql::postgresql::Pipeline;


// Constructors +
Pipeline::Pipeline(PGconn* conn):
  _conn(conn),
  _queries(0),
  _synced(false),
  _owner(true) {
  anch::sql::postgresql::checkIdle(_conn);
  if(PQenterPipelineMode(_conn) != 1) {
    throw anch::sql::postgresql::error("Unable to enter PostgreSQL pipeline mode", _conn);
  }
}
// Constructors -

// Destructor +
Pipeline::~Pipeline() noexcept {
  if(_owner) { // error while sending or reading: the results are ignored
    PGresult* error = NULL;
    try {
      finish(error);
    } catch(...) {
      // Fatal error: the connection is invalidated by the error which is raised
    }
    PQclear(error);
  }
}
// Destructor -

// Methods +
void
Pipeline::command(const char* command) {
  if(PQsendQueryParams(_conn, command, 0, NULL, NULL, NULL, NULL, 0) != 1) {
    throw anch::sql::postgresql::error(std::string("Unable to send ") + command, _conn);
  }
  ++_queries;
}

void
Pipeline::sent() noexcept {
  ++_queries;
}

void
Pipeline::sync() {
  if(_synced) {
    return;
  }
  if(PQpipelineSync(_conn) != 1) { // queries sent but not executed: the connection can not be used anymore
    throw SqlException(std::string("Unable to synchronize PostgreSQL pipeline: ") + PQerrorMessage(_conn), false);
  }
  _synced = true;
}

void
Pipeline::readCommand(const std::string& context) {
  sync();
  PGresult* error = NULL;
  PGresult* res = NULL;
  while((res = PQgetResult(_conn)) != NULL) { // results of the command, ended by NULL
    if(PQresultStatus(res) != PGRES_COMMAND_OK && error == NULL) {
      error = res;
    } else {
      PQclear(res);
    }
  }
  --_queries;
  if(error != NULL) {
    throw anch::sql::postgresql::error(context, _conn, error);
  }
}

uint64_t
Pipeline::readUpdate(PGresult*& error) {
  sync();
  uint64_t nbRows = 0;
  PGresult* res = NULL;
  while((res = PQgetResult(_conn)) != NULL) { // results of the query, ended by NULL
    switch(PQresultStatus(res)) {
    case PGRES_COMMAND_OK:
    case PGRES_TUPLES_OK: // INSERT ... RETURNING
      nbRows += anch::sql::postgresql::affectedRows(res); // 0 for START TRANSACTION and COMMIT
      PQclear(res);
      break;
    case PGRES_PIPELINE_ABORTED: // not executed: a previous query has failed
      PQclear(res);
      break;
    default:
      if(error == NULL) {
	error = res;
      } else {
	PQclear(res);
      }
    }
  }
  --_queries;
  return nbRows;
}

void
Pipeline::leaveResults() noexcept {
  --_queries;
}

uint64_t
Pipeline::finish(PGresult*& error) {
  _owner = false;
  sync();
  uint64_t nbRows = 0;
  while(_queries > 0) {
    nbRows += readUpdate(error);
  }
  PGresult* res = PQgetResult(_conn);
  const bool synced = (PQresultStatus(res) == PGRES_PIPELINE_SYNC); // PQresultStatus(NULL) is PGRES_FATAL_ERROR
  PQclear(res);
  if(!synced || PQexitPipelineMode(_conn) != 1) { // connection state unknown: it can not be used anymore
    PQclear(error);
    error = NULL;
    throw SqlException(std::string("Unable to end PostgreSQL pipeline: ") + PQerrorMessage(_conn), false);
  }
  return nbRows;
}

void
Pipeline::handOver() noexcept {
  _owner = false;
}

void
anch::sql::postgresql::checkIdle(PGconn* conn) {
  if(PQpipelineStatus(conn) != PQ_PIPELINE_OFF) {
    throw SqlException("Another command is already in progress: a result set has not been read until its end",
		       PQstatus(conn) == CONNECTION_OK);
  }
}

void
anch::sql::postgresql::endPipeline(PGconn* conn) noexcept {
  if(PQpipelineStatus(conn) == PQ_PIPELINE_OFF) {
    return;
  }
  PGresult* res = NULL;
  while((res = PQgetResult(conn)) != NULL) { // the synchronization: the results of the query have been read
    const bool synced = (PQresultStatus(res) == PGRES_PIPELINE_SYNC);
    PQclear(res);
    if(synced) {
      break;
    }
  }
  PQexitPipelineMode(conn); // fails only when the connection is broken (fatal error raised by the next statement)
}
// Methods -

#endif // ANCH_SQL_POSTGRESQL

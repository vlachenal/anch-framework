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
#pragma once

#include "anch-postgresql-export.hpp"

#include "sql/preparedStatement.hpp"
#include "sql/postgresqlConnection.hpp"

#include <atomic>
#include <vector>

typedef struct pg_conn PGconn;


namespace anch::sql {

  class PostgreSQLConnection;

  /*!
   * \brief PostgreSQL prepared statement implementation
   *
   * Compile prepared statement in constructor, manage bind and statement execution.
   *
   * \author Vincent Lachenal
   *
   * \since 0.1
   */
  class ANCH_POSTGRESQL_EXPORT PostgreSQLPreparedStatement: public PreparedStatement {

    // Attributes +
  private:
    /*! Statement counter */
    static std::atomic<std::uint64_t> _counter;

    /*! PostgreSQL database connection */
    PGconn* _conn;

    /** PostgreSQL statement identifier */
    std::string _stmtId;

    /*! Parameters types inferred by the server (values are encoded in binary format for them) */
    std::vector<unsigned int> _paramTypes; // Oid of libpq

    /*! Result in binary format: every column type is decoded by the driver (text format otherwise) */
    bool _binaryResult;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref PostgreSQLPreparedStatement constructor
     *
     * \param dbCon the database connection
     * \param query the SQL query
     *
     * \throw SqlException any error
     */
    PostgreSQLPreparedStatement(PGconn* dbCon, const std::string& query);
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref PostgreSQLPreparedStatement destructor
     */
    virtual ~PostgreSQLPreparedStatement() noexcept;
    // Destructor -

    // Methods +
  protected:
    /*!
     * Prepare query (statement prepared again when bound lists change the query)
     *
     * \param query the query to prepare
     *
     * \throw SqlException any error
     */
    virtual void doPrepare(const std::string& query) override;

    /*!
     * Execute prepared statement for SELECT statement
     *
     * \return the result set
     *
     * \throw SqlException any error
     */
    virtual ResultSet* doExecuteQuery() override;

    /*!
     * Execute prepared statement for update database (INSERT, UPDATE, DELETE)
     *
     * \return the number of affected rows
     *
     * \throw SqlException any error
     */
    virtual uint64_t doExecuteUpdate() override;

    /*!
     * Deallocate statement on the server side (protocol close message, also accepted in an aborted transaction ;
     * \c DEALLOCATE with libpq older than 17, skipped in an aborted transaction). Errors are ignored: the statement
     * is deallocated with the session anyway.
     */
    virtual void deallocate() noexcept override;
    // Methods -

  };

}  // anch::sql

#endif // ANCH_SQL_POSTGRESQL

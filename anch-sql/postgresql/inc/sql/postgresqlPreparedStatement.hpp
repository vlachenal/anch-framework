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
typedef struct pg_result PGresult;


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

    friend class PostgreSQLConnection;

    // Attributes +
  private:
    /*! Statement counter */
    static std::atomic<std::uint64_t> _counter;

    /*! PostgreSQL database connection */
    PGconn* _conn;

    /*! Connection which has prepared the statement (its transaction can begin with the statement) */
    PostgreSQLConnection& _session;

    /** PostgreSQL statement identifier */
    std::string _stmtId;

    /*! Parameters types inferred by the server (values are encoded in binary format for them) */
    std::vector<unsigned int> _paramTypes; // Oid of libpq

    /*! Result in binary format: every column type is decoded by the driver (text format otherwise) */
    bool _binaryResult;

    /*! Values of the parameters sent to the server (kept between executions, as the arrays below) */
    std::vector<const char*> _sentValues;

    /*! Lengths of the parameters sent to the server */
    std::vector<int> _sentLengths;

    /*! Formats of the parameters sent to the server ( \c 1 : binary, \c 0 : text) */
    std::vector<int> _sentFormats;

    /*! Parameters encoded for the server (binary format, or text of the values which are neither strings nor bytes) */
    std::vector<std::string> _encoded;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref PostgreSQLPreparedStatement constructor
     *
     * \param connection the connection which prepares the statement
     * \param query the SQL query
     *
     * \throw SqlException any error
     */
    PostgreSQLPreparedStatement(PostgreSQLConnection& connection, const std::string& query);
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
     * Execute prepared statement for SELECT statement (with the \c START \c TRANSACTION of the transaction which
     * begins with it, in one round trip)
     *
     * \return the result set
     *
     * \throw SqlException any error
     */
    virtual ResultSet* doExecuteQuery() override;

    /*!
     * Execute prepared statement for update database (INSERT, UPDATE, DELETE ; with the \c START \c TRANSACTION of
     * the transaction which begins with it, in one round trip)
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

  private:
    /*!
     * Bind parameters and send query to the server: values are encoded in binary format for the types inferred by
     * the server, strings are sent as text and bytes in binary format from the bound values (libpq copies them),
     * other values are sent as text
     *
     * \throw SqlException any error
     */
    void bindParamsAndSend();

    /*!
     * Raise the error of an execution: the statement is invalidated when the database can not execute it anymore
     * (see \ref anch::sql::postgresql::invalidatesStatement )
     *
     * \param error the error result (cleared)
     *
     * \throw SqlException the error
     */
    [[noreturn]] void raiseError(PGresult* error);
    // Methods -

  };

}  // anch::sql

#endif // ANCH_SQL_POSTGRESQL

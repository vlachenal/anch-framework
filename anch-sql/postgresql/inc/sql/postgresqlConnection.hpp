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

#include "sql/connection.hpp"


typedef struct pg_conn PGconn;
typedef struct pg_result PGresult;


namespace anch::sql::postgresql {

  /*!
   * Number of rows affected by a command
   *
   * \param res the command result
   *
   * \return the number of rows (\c 0 when command has no row count)
   *
   * \since 0.2
   */
  ANCH_POSTGRESQL_EXPORT uint64_t affectedRows(PGresult* res) noexcept;

  /*!
   * Build SQL exception from PostgreSQL error: it is fatal when the connection is broken (\c PQstatus )
   *
   * \param message the error context
   * \param conn the PostgreSQL connection
   * \param res the PostgreSQL result (its error message is used when not \c NULL ; it is cleared)
   *
   * \return the exception
   *
   * \since 0.2
   */
  ANCH_POSTGRESQL_EXPORT SqlException error(const std::string& message, PGconn* conn, PGresult* res = NULL);

  /*!
   * Check if a PostgreSQL error invalidates the prepared statement which has been executed: SQLSTATE \c 0A000
   * (\c cached \c plan \c must \c not \c change \c result \c type after a schema change) or \c 26000 (statement
   * deallocated by \c DISCARD \c ALL or \c DEALLOCATE \c ALL )
   *
   * \param res the PostgreSQL result
   *
   * \return \c true when the statement has to be prepared again
   *
   * \since 0.3
   */
  ANCH_POSTGRESQL_EXPORT bool invalidatesStatement(const PGresult* res) noexcept;

}  // anch::sql::postgresql

namespace anch::sql {

  /*!
   * \brief PostgreSQL connection
   *
   * SQL connection implementation through PostgreSQL native library.\n
   * The \c START \c TRANSACTION of a transaction is sent with its first prepared statement, in one round trip
   * (libpq pipeline mode) ; before a statement without parameters, it is sent alone. The values of a batch are sent
   * together, in one round trip, with the \c START \c TRANSACTION and the \c COMMIT of its own transaction.
   *
   * \author Vincent Lachenal
   *
   * \since 0.1
   */
  class ANCH_POSTGRESQL_EXPORT PostgreSQLConnection: public Connection {

    friend class PostgreSQLPreparedStatement;

    // Attributes +
  private:
    /*! PostgreSQL database connection */
    PGconn* _conn;

    /*! The \c START \c TRANSACTION of the transaction is sent with the next statement ( \ref sendStartTransaction ) */
    bool _beginQueued;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref PostgreSQLConnection constructor
     *
     * \param connStr the PostgreSQL connection string
     *
     * \throw SqlException fail to create connection
     */
    PostgreSQLConnection(const std::string& connStr);

    /*!
     * \ref PostgreSQLConnection constructor
     *
     * \param config the PostgreSQL database configuration
     *
     * \throw SqlException fail to create connection
     */
    PostgreSQLConnection(const SqlConnectionConfiguration& config);

    /*!
     * Prohibit \ref PostgreSQLConnection copy constructor
     */
    PostgreSQLConnection(const PostgreSQLConnection&) = delete;
    // Constructors -

    // Destructor +
    /*!
     * \ref PostgreSQLConnection destructor
     */
    virtual ~PostgreSQLConnection() noexcept;
    // Destructor -

    // Methods +
  protected:
    /*!
     * Execute SQL select query
     *
     * \param query the SQL query to execute
     *
     * \return the result set
     *
     * \throw SqlException any error
     */
    virtual ResultSet* executeQuery(const std::string& query) override;

    /*!
     * Execute SQL update query
     *
     * \param query the SQL query to execute
     *
     * \return the number of updated rows
     *
     * \throw SqlException any error
     */
    virtual uint64_t executeUpdate(const std::string& query) override;

    /*!
     * Check PostgreSQL connection status (\c PQstatus )
     *
     * \return \c true when connection is \c CONNECTION_OK , \c false otherwise
     */
    virtual bool checkConnection() const noexcept override;

    /*!
     * Send commit to database server
     *
     * \throw SqlException fail to commit transaction
     */
    virtual void sendCommit() override;

    /*!
     * Send rollback to database server (nothing to send when the transaction has not been sent or has already ended:
     * \c COMMIT in error, ...)
     *
     * \throw SqlException fail to rollback transaction
     */
    virtual void sendRollback() override;

    /*!
     * Start transaction: \c START \c TRANSACTION is sent with the next statement
     */
    virtual void sendStartTransaction() override;

    /*!
     * Send SQL query to prepare SQL statement
     *
     * \param query the SQL query
     *
     * \return the prepared statement
     *
     * \throw SqlException any error
     */
    virtual PreparedStatement* makePrepared(const std::string& query) override;

    /*!
     * Execute a batch in one round trip (pipeline): the values are sent without waiting for their results, then
     * the results are read. A value which changes the query (bound lists) starts another pipeline.
     *
     * \param stmt the prepared statement
     * \param next the function which binds the parameters of the next value to the statement
     * \param commit the batch has its own transaction: its \c COMMIT is sent with the values
     *
     * \return the number of affected rows
     *
     * \throw SqlException any error (the values after the failing one have not been executed)
     *
     * \since 0.5
     */
    virtual uint64_t executeBatch(PreparedStatement& stmt, const std::function<bool()>& next, bool commit) override;

    /*!
     * Execute the queries in one round trip (pipeline), with the \c START \c TRANSACTION when the transaction begins
     * with them
     *
     * \param queries the queries
     * \param commit the pipeline has its own transaction: its \c COMMIT is sent with the queries when none of them
     *        gives rows, otherwise after the rows have been read (an error while reading them cancels the changes)
     *
     * \throw SqlException any error (the queries after the failing one have not been executed)
     *
     * \since 0.6
     */
    virtual void executePipeline(std::span<anch::sql::PipelineQuery* const> queries, bool commit) override;

  private:
    /*!
     * Send the \c START \c TRANSACTION alone before a statement which can not be sent with it (statement without
     * parameters)
     *
     * \throw SqlException any error
     */
    void sendQueuedBegin();
    // Methods -

  };

}  // anch::sql

#endif // ANCH_SQL_POSTGRESQL

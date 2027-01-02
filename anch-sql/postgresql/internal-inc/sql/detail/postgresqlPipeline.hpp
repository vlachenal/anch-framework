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
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "libpq-fe.h"

#ifndef LIBPQ_HAS_PIPELINING
#error "AnCH PostgreSQL driver needs libpq 14 or later (pipeline mode)"
#endif


namespace anch::sql::postgresql {

  /*!
   * \brief Queries sent together, in one round trip (libpq pipeline mode)
   *
   * The constructor enters the pipeline mode. The queries are executed by the server after the synchronization
   * ( \ref sync ) ; \ref finish reads every result and leaves the pipeline mode. After an error, the following queries
   * are not executed (\c PGRES_PIPELINE_ABORTED ).\n
   * The destructor ends an unfinished pipeline (error while sending: the results are read and ignored).
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class Pipeline {

    // Attributes +
  private:
    /*! PostgreSQL connection */
    PGconn* _conn;

    /*! Number of queries whose results have not been read */
    std::size_t _queries;

    /*! Is the synchronization sent */
    bool _synced;

    /*! Does this object end the pipeline ( \c false once it is finished or handed over to a result set) */
    bool _owner;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Pipeline constructor: enter the pipeline mode
     *
     * \param conn the PostgreSQL connection
     *
     * \throw SqlException connection already in pipeline mode (non fatal: see \ref checkIdle ), any error
     */
    explicit Pipeline(PGconn* conn);

    /*!
     * Prohibit \ref Pipeline copy constructor
     */
    Pipeline(const Pipeline&) = delete;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref Pipeline destructor: end an unfinished pipeline (its results are ignored)
     */
    ~Pipeline() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Send a command without parameter ( \c START \c TRANSACTION , \c COMMIT )
     *
     * \param command the command
     *
     * \throw SqlException any error
     */
    void command(const char* command);

    /*!
     * Count a query sent by the caller ( \c PQsendQueryPrepared )
     */
    void sent() noexcept;

    /*!
     * Send the synchronization (once): the server executes the queries, their results can be read
     *
     * \throw SqlException any error (fatal)
     */
    void sync();

    /*!
     * Synchronize and read the results of the next query, a command ( \c START \c TRANSACTION )
     *
     * \param context the error context
     *
     * \throw SqlException the error of the command (the destructor reads the other results)
     */
    void readCommand(const std::string& context);

    /*!
     * Synchronize and read the results of the next query, except its rows
     *
     * \param error set to the error result when the query has failed (to clear), if it was \c NULL
     *
     * \return the number of rows affected by the query
     *
     * \throw SqlException any error of the synchronization (fatal)
     */
    uint64_t readUpdate(PGresult*& error);

    /*!
     * Leave the results of the next query to a result set, which reads them until their end (the synchronization has
     * to be sent)
     */
    void leaveResults() noexcept;

    /*!
     * Synchronize, read every result and leave the pipeline mode
     *
     * \param error set to the first error result (to clear), \c NULL without error (the queries after it have not
     *        been executed)
     *
     * \return the number of rows affected by the queries
     *
     * \throw SqlException the pipeline can not be ended (fatal)
     */
    uint64_t finish(PGresult*& error);

    /*!
     * Hand the end of the pipeline over to the result set of the last query (see \ref endPipeline )
     */
    void handOver() noexcept;
    // Methods -

  };

  /*!
   * Check that no query of a pipeline is waiting to be read before sending a statement (a result set of a pipeline
   * has not been read until its end: libpq would queue the statement in the pipeline)
   *
   * \param conn the PostgreSQL connection
   *
   * \throw SqlException connection in pipeline mode (fatal when the connection is broken)
   */
  void checkIdle(PGconn* conn);

  /*!
   * End the pipeline of a query whose results have been read: read the synchronization and leave the pipeline mode
   * (nothing to do when the connection is not in pipeline mode)
   *
   * \param conn the PostgreSQL connection
   */
  void endPipeline(PGconn* conn) noexcept;

}  // anch::sql::postgresql

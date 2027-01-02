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

#include "sql/resultSet.hpp"


typedef struct pg_conn PGconn;
typedef struct pg_result PGresult;


namespace anch::sql {

  /*!
   * \brief PostgreSQL result set implementation
   *
   * Implements \ref ResultSet for PostgreSQL
   *
   * \author Vincent Lachenal
   *
   * \since 0.1
   */
  class PostgreSQLResultSet: public ResultSet {

    // Attributes +
  private:
    /*! PostgreSQL database connection */
    PGconn* _conn;

    /*! PostgreSQL result */
    PGresult* _result;

    /*! Current row in current result */
    int _currentRow;

    /*! Number of rows in current result */
    int _nbRows;

    /*! Number of fields in result */
    int _nbFields;

    /*! Every result of the query has been read: the connection can be used again (pipeline of the query ended) */
    bool _ended;

    /*! The pipeline is ended after the results of the query (it is the last one) */
    bool _last;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref PostgreSQLResultSet constructor
     *
     * \param conn the PostgreSQL database connection
     * \param last the query is the last one of its pipeline, or is not in a pipeline ; \c false when the pipeline is
     *        ended by its owner
     */
    PostgreSQLResultSet(PGconn* conn, bool last = true) noexcept;

  private:
    /*!
     * End the pipeline of the query once its results have been read, unless its owner does it
     */
    void endPipeline() noexcept;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref PostgreSQLResultSet destructor
     */
    virtual ~PostgreSQLResultSet() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Number of rows of the current result (PostgreSQL gives the whole result at once), known once \ref next has
     * been called ; after the last row, number of rows of the last result
     *
     * \return the number of rows, \c std::nullopt before the first call of \ref next
     *
     * \since 0.5
     */
    virtual std::optional<std::size_t> rowCount() const noexcept override;

  protected:
    /*!
     * Fetch next row in SQL result set.
     *
     * \return \c true if next row exists, \c false otherwise
     *
     * \throw SqlException any error
     */
    virtual bool fetchNext() override;

  protected:
    /*!
     * Retrieve the value of a field of the current row
     *
     * \param idx the field index
     *
     * \return the value ( \c std::monostate for \c NULL )
     *
     * \throw SqlException any error
     */
    virtual anch::sql::Value getValue(std::size_t idx) override;

    /*!
     * Retrieve a field of the current row as character string: texts are copied from the result, UUID in binary
     * format are written directly, other values are converted from \ref getValue
     *
     * \param idx the field index
     * \param out the result, set only if field is not \c NULL
     *
     * \return \c true if field is \c NULL , \c false otherwise
     *
     * \throw SqlException any error
     */
    virtual bool readString(std::size_t idx, std::string& out) override;

    /*!
     * Retrieve SQL timestamp formatter
     *
     * \return the SQL timestamp formatter
     */
    virtual const anch::date::DateFormatter& getTimestampFormatter() override;
    // Methods -

  };

}  // anch::sql

#endif // ANCH_SQL_POSTGRESQL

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
#ifdef ANCH_SQL_SQLITE3
#pragma once

#include "sql/resultSet.hpp"

struct sqlite3_stmt;


namespace anch::sql {

  /*!
   * \brief SQLite3 result set implementation
   *
   * Implements \ref ResultSet for SQLite3
   *
   * \author Vincent Lachenal
   *
   * \since 0.1
   */
  class SQLite3ResultSet: public ResultSet {

    // Attributes +
  private:
    /*! PostgreSQL result */
    sqlite3_stmt* _stmt;

    /*! Prepared statement flag */
    bool _prepared;

    /*! Number of columns */
    int _nbFields;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref SQLite3ResultSet constructor
     *
     * \param stmt the SQLite3 statement
     * \param prepared prepared statement or not (default to not)
     */
    SQLite3ResultSet(sqlite3_stmt* stmt, bool prepared = false) noexcept;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref SQLite3ResultSet destructor
     */
    virtual ~SQLite3ResultSet();
    // Destructor -

    // Methods +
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
     * Retrieve the value of a field of the current row with its SQLite storage class: \c INTEGER ( \c int64_t ),
     * \c REAL ( \c double ), \c TEXT ( \c std::string ), \c BLOB ( \c anch::sql::Bytes ) or \c NULL
     *
     * \param idx the field index
     *
     * \return the value ( \c std::monostate for \c NULL )
     *
     * \throw SqlException any error
     */
    virtual anch::sql::Value getValue(std::size_t idx) override;

    /*!
     * Retrieve a field as character string: texts are copied without intermediate \c anch::sql::Value
     *
     * \param idx the field index
     * \param out the result, set only if field is not \c NULL
     *
     * \return \c true if field is \c NULL , \c false otherwise
     *
     * \throw SqlException any error
     *
     * \since 0.5
     */
    virtual bool readString(std::size_t idx, std::string& out) override;

    /*!
     * Retrieve SQL timestamp formatter
     *
     * \return the SQL timestamp formatter
     */
    virtual const anch::date::DateFormatter& getTimestampFormatter() override;

    /*!
     * Parse the text of a point in time: texts without offset are in UTC, as SQLite writes ( \c CURRENT_TIMESTAMP ,
     * \c datetime , ...) and reads them: <tt>YYYY-MM-DD HH:MM:SS[.fraction][offset]</tt> ( \c T instead of the space
     * is accepted)
     *
     * \param text the text
     *
     * \return the point in time
     *
     * \throw std::invalid_argument invalid text
     */
    virtual anch::date::DateTime parseTimestamp(const std::string& text) override;
    // Methods -

  };

}  // anch::sql

#endif // ANCH_SQL_SQLITE3

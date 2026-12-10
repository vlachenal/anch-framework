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
#ifdef ANCH_SQL_MYSQL
#pragma once

#include "anch-mysql-export.hpp"

#include "mysql.h"
#include "sql/resultSet.hpp"

#include <list>
#include <optional>
#include <string>
#include <vector>

#ifndef LIBMARIADB
typedef bool my_bool;
#endif

namespace anch::sql {

  /*!
   * \brief MySQL result set implementation for prepared statement ... shitty API
   *
   * Implements \ref ResultSet for MySQL for prepared statement
   *
   * \author Vincent Lachenal
   *
   * \since 0.1
   */
  class ANCH_MYSQL_EXPORT MySQLPreparedStatementResultSet: public ResultSet {

    // Attributes +
  private:
    /*! MySQL statement */
    MYSQL_STMT* _stmt;

  public:
    /*!
     * \brief Column buffers, bound according to the column type
     *
     * \since 0.4
     */
    struct Column {
      /*! Value kind */
      enum class Kind {
	/*! Integers ( \c MYSQL_TYPE_LONGLONG , signed or unsigned) */
	INTEGER,
	/*! Floating point numbers ( \c MYSQL_TYPE_DOUBLE ) */
	REAL,
	/*! Dates ( \c MYSQL_TYPE_DATE ) */
	DATE,
	/*! Times ( \c MYSQL_TYPE_TIME ) */
	TIME,
	/*! Points in time ( \c MYSQL_TYPE_DATETIME , UTC) */
	DATETIME,
	/*! Texts ( \c MYSQL_TYPE_STRING : texts, \c DECIMAL , ...) */
	TEXT,
	/*! Binary values ( \c MYSQL_TYPE_BLOB : binary character set) */
	BYTES
      };

      /*! The value kind */
      Kind kind = Kind::TEXT;

      /*! Unsigned integer */
      bool isUnsigned = false;

      /*! Integer buffer */
      int64_t integer = 0;

      /*! Floating point number buffer */
      double real = 0.;

      /*! Dates and times buffer */
      MYSQL_TIME time{};

      /*! Texts and binary values buffer (bounded size: truncated values are read again with their real size) */
      std::vector<char> buffer;
    };

  private:
    /*! Columns buffers */
    std::vector<Column> _columns;

    /*! Columns values of current row */
    std::vector<anch::sql::Value> _values;

    /*! Columns length */
    std::vector<unsigned long> _lengths;

    /*! Columns null flags */
    std::vector<my_bool> _nulls;

    /*! Columns truncation flags */
    std::vector<my_bool> _errors;

    /*! MySQL result binding */
    std::vector<MYSQL_BIND> _binds;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref MySQLPreparedStatementResultSet constructor
     *
     * \param stmt the MySQL statement
     *
     * \throw SqlException any error
     */
    MySQLPreparedStatementResultSet(MYSQL_STMT* stmt);
    // Constructors -

    // Destructor +
    /*!
     * \ref MySQLPreparedStatementResultSet destructor
     */
    virtual ~MySQLPreparedStatementResultSet() noexcept;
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
     * Retrieve the value of a field of the current row with its type: integers ( \c int64_t , \c uint64_t ),
     * \c double , \c anch::date::Date , \c anch::date::Time , \c anch::date::DateTime (UTC), binary values
     * ( \c anch::sql::Bytes ) and texts (texts, \c DECIMAL , zero dates, ...)
     *
     * \param idx the field index
     *
     * \return the value ( \c std::monostate for \c NULL )
     *
     * \throw SqlException any error
     */
    virtual anch::sql::Value getValue(std::size_t idx) override;

    /*!
     * Retrieve SQL timestamp formatter
     *
     * \return the SQL timestamp formatter
     */
    virtual const anch::date::DateFormatter& getTimestampFormatter() override;
    // Methods -

  };

}  // anch::sql

#endif // ANCH_SQL_MYSQL

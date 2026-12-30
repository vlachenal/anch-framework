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

#include "sql/preparedStatement.hpp"
#include "sql/mysqlConnection.hpp"

#include <atomic>
#include <string>
#include <vector>

#include "mysql.h"

//typedef struct st_mysql_stmt MYSQL_STMT;
//struct MYSQL_STMT;

namespace anch::sql {

  class MySQLConnection;

  /*!
   * \brief MySQL prepared statement implementation
   *
   * Compile prepared statement in constructor, manage bind and statement execution.
   *
   * \author Vincent Lachenal
   *
   * \since 0.1
   */
  class MySQLPreparedStatement: public PreparedStatement {

    // Attributes +
  private:
    /*! Statement counter */
    static std::atomic<std::uint64_t> _counter;

    /*! MySQL statement */
    MYSQL_STMT* _stmt;

    /*! MySQL statement identifier */
    std::string _stmtId;

    /*!
     * \brief Storage of a parameter value which is not given by the statement
     */
    struct ParamBuffer {
      /*! Booleans ( \c MYSQL_TYPE_TINY ) */
      signed char flag = 0;

      /*! Dates, times and points in time */
      MYSQL_TIME time{};

      /*! Texts of other values ( \c anch::date::OffsetTime , \c anch::UUID , ...) */
      std::string text;
    };

    /*! Parameters bindings (kept between executions, as their buffers) */
    std::vector<MYSQL_BIND> _binds;

    /*! Buffers of the parameters (bindings point to them) */
    std::vector<ParamBuffer> _buffers;

    /*!
     * Columns length of the results. They are not in the result sets: the library of MySQL keeps their addresses, and
     * writes them as soon as the statement is executed again, before the next result set is bound.
     */
    std::vector<unsigned long> _lengths;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref MySQLPreparedStatement constructor
     *
     * \param dbCon the database connection
     * \param query the SQL query
     *
     * \throw SqlException any error
     */
    MySQLPreparedStatement(MYSQL* dbCon, const std::string& query);
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref MySQLPreparedStatement destructor
     */
    virtual ~MySQLPreparedStatement() noexcept;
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

  private:
    /*!
     * Bind parameters and execute statement
     *
     * \throw SqlException any error
     */
    void bindParamsAndSend();

    /*!
     * Bind a parameter
     *
     * \param bind the MySQL binding
     * \param buffer the storage of the value when it is not given by the statement
     * \param value the value
     */
    static void bindValue(MYSQL_BIND& bind, ParamBuffer& buffer, const anch::sql::Value& value);
    // Methods -

  };

}  // anch::sql

#endif // ANCH_SQL_MYSQL

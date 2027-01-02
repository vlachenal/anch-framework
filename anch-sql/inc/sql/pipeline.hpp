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
#pragma once

#include "anch-sql-export.hpp"

#include <concepts>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "sql/fields.hpp"
#include "sql/parameters.hpp"
#include "sql/preparedStatement.hpp"
#include "sql/resultSet.hpp"
#include "sql/rows.hpp"


namespace anch::sql {

  /*!
   * \brief Query of a pipeline ( \ref Connection::pipeline )
   *
   * Query text, its parameters, and what is done with its result. Queries are made by \ref one , \ref list and
   * \ref execute ; drivers see them in \ref Connection::executePipeline .
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  class ANCH_SQL_EXPORT PipelineQuery {

    // Attributes +
  private:
    /*! SQL query */
    std::string _query;

    /*! Bind the parameters to the prepared query */
    std::function<void(PreparedStatement&)> _binder;
    // Attributes -

    // Constructors +
  protected:
    /*!
     * \ref PipelineQuery constructor
     *
     * \param query the SQL query
     * \param binder the function which binds the parameters to the prepared query
     */
    PipelineQuery(std::string query, std::function<void(PreparedStatement&)> binder);

    /*! Copy constructor: queries are values */
    PipelineQuery(const PipelineQuery&) = default;

    /*! Move constructor: queries are values */
    PipelineQuery(PipelineQuery&&) = default;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref PipelineQuery destructor
     */
    virtual ~PipelineQuery();
    // Destructor -

    // Methods +
  public:
    /*!
     * SQL query getter
     *
     * \return the SQL query
     */
    const std::string& getQuery() const noexcept;

    /*!
     * Bind the parameters
     *
     * \param stmt the prepared query
     *
     * \throw SqlException unknown parameter
     */
    void bind(PreparedStatement& stmt) const;

    /*!
     * Kind of query
     *
     * \return \c true when the query is executed for its number of affected rows ( \ref updated ), \c false when its
     *         rows are read ( \ref read )
     */
    virtual bool isUpdate() const noexcept = 0;

    /*!
     * Read the rows, keep them and delete the result set (nothing is kept by default)
     *
     * \param res the result set
     *
     * \throw SqlException any error
     */
    virtual void read(ResultSet* res);

    /*!
     * Keep the number of affected rows (ignored by default)
     *
     * \param rows the number of affected rows
     */
    virtual void updated(uint64_t rows) noexcept;
    // Methods -

  };

  /*!
   * \brief Query of at most one row: see \ref one
   *
   * \tparam T the row type
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  template<anch::sql::Row T>
  class OneQuery: public PipelineQuery {

    // Attributes +
  public:
    /*! Result type */
    using Result = std::optional<T>;

  private:
    /*! The result */
    Result _result;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref OneQuery constructor
     *
     * \param query the SQL query
     * \param binder the function which binds the parameters to the prepared query
     */
    OneQuery(std::string query, std::function<void(PreparedStatement&)> binder);
    // Constructors -

    // Methods +
  public:
    /*!
     * The row of this query is read
     *
     * \return \c false
     */
    virtual bool isUpdate() const noexcept override;

    /*!
     * Read the row
     *
     * \param res the result set
     *
     * \throw SqlException more than one row, or any error
     */
    virtual void read(ResultSet* res) override;

    /*!
     * Give the result, once
     *
     * \return the row, \c std::nullopt without row
     */
    Result take() noexcept;
    // Methods -

  };

  /*!
   * \brief Query of rows: see \ref list
   *
   * \tparam T the row type
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  template<anch::sql::Row T>
  class ListQuery: public PipelineQuery {

    // Attributes +
  public:
    /*! Result type */
    using Result = std::vector<T>;

  private:
    /*! The result */
    Result _result;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref ListQuery constructor
     *
     * \param query the SQL query
     * \param binder the function which binds the parameters to the prepared query
     */
    ListQuery(std::string query, std::function<void(PreparedStatement&)> binder);
    // Constructors -

    // Methods +
  public:
    /*!
     * The rows of this query are read
     *
     * \return \c false
     */
    virtual bool isUpdate() const noexcept override;

    /*!
     * Read the rows
     *
     * \param res the result set
     *
     * \throw SqlException any error
     */
    virtual void read(ResultSet* res) override;

    /*!
     * Give the result, once
     *
     * \return the rows
     */
    Result take() noexcept;
    // Methods -

  };

  /*!
   * \brief Query executed for its number of affected rows: see \ref execute
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  class ANCH_SQL_EXPORT ExecuteQuery: public PipelineQuery {

    // Attributes +
  public:
    /*! Result type */
    using Result = uint64_t;

  private:
    /*! The result */
    Result _result;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref ExecuteQuery constructor
     *
     * \param query the SQL query
     * \param binder the function which binds the parameters to the prepared query
     */
    ExecuteQuery(std::string query, std::function<void(PreparedStatement&)> binder);
    // Constructors -

    // Methods +
  public:
    /*!
     * This query gives a number of affected rows
     *
     * \return \c true
     */
    virtual bool isUpdate() const noexcept override;

    /*!
     * Keep the number of affected rows
     *
     * \param rows the number of affected rows
     */
    virtual void updated(uint64_t rows) noexcept override;

    /*!
     * Give the result
     *
     * \return the number of affected rows
     */
    Result take() const noexcept;
    // Methods -

  };

  /*!
   * Query of a pipeline: query which gives its result with its type
   *
   * \tparam Q the query type
   *
   * \since 0.6
   */
  template<typename Q>
  concept PipelineItem = std::derived_from<Q, anch::sql::PipelineQuery> && std::move_constructible<Q>
    && requires(Q query) {
    { query.take() } -> std::same_as<typename Q::Result>;
  };

  /*!
   * Query of at most one row, for \ref Connection::pipeline (see \ref Connection::queryOne )
   *
   * \tparam T the row type: described object, or type of the only column
   *
   * \param query the SQL query
   * \param parameters the query parameters
   *
   * \return the query, whose result is a \c std::optional<T>
   *
   * \since 0.6
   */
  template<anch::sql::Row T>
  OneQuery<T> one(std::string query, anch::sql::Parameters parameters = {});

  /*!
   * Query of at most one row, for \ref Connection::pipeline , whose parameters are the fields of an object
   *
   * \tparam T the row type: described object, or type of the only column
   * \tparam U the object type
   *
   * \param query the SQL query
   * \param fields the fields (the object has to live until the pipeline has been executed)
   *
   * \return the query, whose result is a \c std::optional<T>
   *
   * \since 0.6
   */
  template<anch::sql::Row T, anch::Described U>
  OneQuery<T> one(std::string query, const anch::sql::FieldsOf<U>& fields);

  /*!
   * Query of rows, for \ref Connection::pipeline (see \ref Connection::queryList )
   *
   * \tparam T the row type: described object, or type of the only column
   *
   * \param query the SQL query
   * \param parameters the query parameters
   *
   * \return the query, whose result is a \c std::vector<T>
   *
   * \since 0.6
   */
  template<anch::sql::Row T>
  ListQuery<T> list(std::string query, anch::sql::Parameters parameters = {});

  /*!
   * Query of rows, for \ref Connection::pipeline , whose parameters are the fields of an object
   *
   * \tparam T the row type: described object, or type of the only column
   * \tparam U the object type
   *
   * \param query the SQL query
   * \param fields the fields (the object has to live until the pipeline has been executed)
   *
   * \return the query, whose result is a \c std::vector<T>
   *
   * \since 0.6
   */
  template<anch::sql::Row T, anch::Described U>
  ListQuery<T> list(std::string query, const anch::sql::FieldsOf<U>& fields);

  /*!
   * Query which changes data, for \ref Connection::pipeline (see \ref Connection::update )
   *
   * \param query the SQL query
   * \param parameters the query parameters
   *
   * \return the query, whose result is the number of affected rows ( \c uint64_t )
   *
   * \since 0.6
   */
  ANCH_SQL_EXPORT ExecuteQuery execute(std::string query, anch::sql::Parameters parameters = {});

  /*!
   * Query which changes data, for \ref Connection::pipeline , whose parameters are the fields of an object
   *
   * \tparam U the object type
   *
   * \param query the SQL query
   * \param fields the fields (the object has to live until the pipeline has been executed)
   *
   * \return the query, whose result is the number of affected rows ( \c uint64_t )
   *
   * \since 0.6
   */
  template<anch::Described U>
  ExecuteQuery execute(std::string query, const anch::sql::FieldsOf<U>& fields);

}  // anch::sql

#include "sql/connection.hpp" // it includes the implementation, which needs it

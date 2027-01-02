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

#include <cstddef>
#include <cstdint>
#include <list>
#include <optional>
#include <ostream>
#include <sstream>
#include <string>

#include "sql/builder/fieldsBuilder.hpp"
#include "sql/builder/clausesBuilder.hpp"
#include "sql/builder/sqlQuery.hpp"


namespace anch::sql {

  extern SelectBuilder select();
  class FromBuilder;

  /*!
   * \brief Dynamic SQL select request builder
   *
   * Dynamic SQL select request builder
   *
   * \author Vincent Lachenal
   *
   * \since 0.1
   */
  class ANCH_SQL_EXPORT SelectBuilder {
    friend SelectBuilder anch::sql::select();
    friend class anch::sql::FieldsBuilder;
    friend class anch::sql::FromBuilder;
    friend class anch::sql::ClausesBuilder;

    /*!
     * \ref SelectBuilder stream insertion operator
     *
     * \param stream the output stream
     * \param builder the \ref SelectBuilder
     *
     * \return the output stream
     */
    friend std::ostream& operator<<(std::ostream& stream, const SelectBuilder& builder);

    // Attributes +
  private:
    /*! SQL request string buffer */
    std::ostringstream _buffer;

    /*! Position of the \c FROM of the query in the buffer (not the one of a field), when there is one */
    std::optional<std::size_t> _from;

    /*! Named parameters of the query */
    anch::sql::Parameters _parameters;
    // Attributes -

    // Constructors +
  private:
    /*!
     * \ref SelectBuilder private constructor.\n
     * Only select function will initialize this object.
     */
    SelectBuilder();
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref SelectBuilder destructor
     */
    virtual ~SelectBuilder();
    // Destructor -

    // SQL commands +
  public:
    /*!
     * Add \c DISTINCT command
     *
     * \return \c this
     */
    SelectBuilder& distinct();

    /*!
     * Intialize a new fields builder
     *
     * \return the fields builder
     */
    anch::sql::FieldsBuilder field(const std::string& column);

    /*!
     * Add SQL <tt>GROUP BY</tt> command
     *
     * \param column the first column to group by
     *
     * \return a new \ref FieldsBuilder to add other columns
     */
    anch::sql::FieldsBuilder groupBy(const std::string& column);

    /*!
     * Add SQL <tt>ORDER BY</tt> command
     *
     * \param column the first column to group by
     *
     * \return a new \ref FieldsBuilder to add other columns
     */
    anch::sql::FieldsBuilder orderBy(const std::string& column);

    /*!
     * Add SQL \c HAVING command and its clauses if not empty
     *
     * \param clauses the clauses
     *
     * \return \c this
     */
    SelectBuilder& having(anch::sql::ClausesBuilder& clauses);

    /*!
     * Add \c UNION to other SQL request
     *
     * \param other the other SQL request
     *
     * \return \c this
     */
    SelectBuilder& unionOnce(SelectBuilder& other);

    /*!
     * Add \c UNION to other SQL request
     *
     * \param other the other SQL request
     *
     * \return \c this
     */
    SelectBuilder& unionAll(SelectBuilder& other);

    /*!
     * Add <tt>OFFSET n ROWS</tt>
     *
     * \param offset the offset value
     *
     * \return \c this
     */
    SelectBuilder& offset(int64_t offset);

    /*!
     * Add <tt>FETCH FIRST n ROWS ONLY</tt>
     *
     * \param limit the limit value
     *
     * \return \c this
     */
    SelectBuilder& fetch(uint64_t limit);

    /*!
     * Modify current query to add apply \c row_number window function as define in SQL:2003 standard.\n
     * The query becomes a subquery, with one more column: what is added afterwards ( \c orderBy , ...) applies to the
     * filtered rows.
     *
     * \param alias the current query table alias
     * \param rowColumn the row column alias
     * \param order the \c ORDER instruction
     * \param min the number of the first row (from 1), 0 to begin with the first one
     * \param max the number of the row after the last one (excluded), 0 for no limit
     *
     * \return \c this
     */
    SelectBuilder& windowByRowNumber(const std::string& alias, const std::string& rowColumn, const std::string& order, uint32_t min, uint32_t max);

    /*!
     * Modify current query to add apply \c rank window function as define in SQL:2003 standard.\n
     * The query becomes a subquery, with one more column: what is added afterwards ( \c orderBy , ...) applies to the
     * filtered rows.
     *
     * \param alias the current query table alias
     * \param rowColumn the row column alias
     * \param order the \c ORDER instruction
     * \param min the number of the first row (from 1), 0 to begin with the first one
     * \param max the number of the row after the last one (excluded), 0 for no limit
     *
     * \return \c this
     */
    SelectBuilder& windowByRank(const std::string& alias, const std::string& rowColumn, const std::string& order, uint32_t min, uint32_t max);
    // SQL commands -

    // Methods +
    /*!
     * Build SQL query
     *
     * \return the query and its prepared statement values
     */
    anch::sql::SQLQuery build();

  private:
    /*!
     * Begin the \c FROM part of the query
     *
     * \return the buffer, to add what the rows are selected from
     */
    std::ostream& from();

    /**
     * Modify current query to add window function as define in SQL:2003 standard.
     *
     * \param function the window function to apply
     * \param alias the current query table alias
     * \param rowColumn the row column alias
     * \param order thise \c ORDER instruction
     * \param min the number of the first row (from 1), 0 to begin with the first one
     * \param max the number of the row after the last one (excluded), 0 for no limit
     */
    void window(const std::string& function, const std::string& alias, const std::string& rowColumn, const std::string& order, uint32_t min, uint32_t max);
    // Methods -

  };

  /*!
   * \ref SelectBuilder stream insertion operator (declared at namespace level to be exported)
   *
   * \param stream the output stream
   * \param builder the \ref SelectBuilder
   *
   * \return the output stream
   */
  ANCH_SQL_EXPORT std::ostream& operator<<(std::ostream& stream, const SelectBuilder& builder);

}  // anch::sql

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

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "mapping.hpp"
#include "sql/resultSet.hpp"

namespace anch::sql {

  /*!
   * Value which can be read from a result set column ( \c ResultSet::get<V> ): strings, integers (16, 32 and 64 bits),
   * floating point numbers, booleans, dates ( \c anch::date::Date , \c anch::date::Time , \c anch::date::OffsetTime ,
   * \c anch::date::DateTime , \c std::chrono::sys_time ) and \c anch::UUID (with \c ANCH_UUID )
   *
   * \tparam V the value type
   *
   * \since 0.3
   */
  template<typename V>
  concept ReadableScalar = std::same_as<V, std::string>
    || std::same_as<V, int16_t> || std::same_as<V, int32_t> || std::same_as<V, int64_t>
    || std::same_as<V, uint16_t> || std::same_as<V, uint32_t> || std::same_as<V, uint64_t>
    || std::same_as<V, double> || std::same_as<V, float> || std::same_as<V, bool>
    || std::same_as<V, anch::date::Date> || std::same_as<V, anch::date::Time> || std::same_as<V, anch::date::DateTime>
    || std::same_as<V, anch::date::OffsetTime> || std::same_as<V, anch::sql::Bytes>
    || anch::sql::SystemTimePoint<V>
#ifdef ANCH_UUID
    || std::same_as<V, anch::UUID>
#endif
    ;

  /*!
   * Value which can be read from a result set column: \c ReadableScalar value or \c std::optional of it (
   * \c std::nullopt for SQL \c NULL ; a \c NULL column read in another value is an error)
   *
   * \tparam V the value type
   *
   * \since 0.3
   */
  template<typename V>
  concept Readable = anch::sql::ReadableScalar<V>
    || (requires { typename V::value_type; } && std::same_as<V, std::optional<typename V::value_type>>
	&& anch::sql::ReadableScalar<typename V::value_type>);

  /*!
   * Type of a result row ( \c Connection::queryList , \c rowAs , ...): object described by its common description
   * ( \c anch::Mapping<T> , anch-utils ; default constructible), or \c Readable value (first column)
   *
   * \tparam T the row type
   *
   * \since 0.3
   */
  template<typename T>
  concept Row = (anch::Described<T> && std::default_initializable<T>) || anch::sql::Readable<T>;

  /*!
   * \brief Result columns of a described type: the common description of objects ( \c anch::Mapping<T> , anch-utils)
   * registered to read result rows
   *
   * Each field which can be written (member or setter) is filled with the column of the same name (ASCII case is
   * ignored: PostgreSQL gives unquoted names in lowercase) ; fields which are only read (getter) are ignored. Fields
   * values have to be \ref Readable : a field of another type (nested object, collection, ...) is refused at compile
   * time. Constraints are not checked (validate objects with \c anch::val::validate ).
   *
   * \tparam T the described type
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  template<anch::Described T>
  class RowMapper {
  public:
    /*!
     * \brief Field which can be written
     */
    struct Field {
      /*! Field name */
      std::string name;

      /*! Field value writer: column index, column name */
      std::function<void(T&, ResultSet&, std::size_t, std::string_view)> write;
    };

    // Attributes +
  private:
    /*! Fields, in registration order */
    std::vector<Field> _fields;
    // Attributes -

    // Constructors +
  private:
    /*!
     * \ref RowMapper constructor: registers the fields of the description
     */
    RowMapper();
    // Constructors -

    // Methods +
  public:
    /*!
     * Mapper of \c T (built once)
     *
     * \return the mapper
     */
    static const RowMapper<T>& instance();

    /*!
     * Find field of a column: field of the same name, or of the same name ignoring ASCII case
     *
     * \param column the column name
     *
     * \return the field, \c nullptr when \c T has no such field (or when it is only read)
     */
    const Field* find(std::string_view column) const noexcept;

    /*!
     * Fields getter
     *
     * \return the fields which can be written, in registration order
     */
    const std::vector<Field>& fields() const noexcept;

    // Fields registration (anch::ObjectMapper concept ; constraints are ignored) +
    /*!
     * Register field by member
     *
     * \tparam P the field type
     * \tparam C the constraints types
     *
     * \param name the field name
     * \param member the member
     *
     * \return \c this
     */
    template<typename P, typename... C>
    RowMapper<T>& registerField(const std::string& name, P T::* member, C&&...);

    /*!
     * Register field by getter: ignored (the field can not be written)
     *
     * \tparam P the field type
     * \tparam C the constraints types
     *
     * \return \c this
     */
    template<typename P, typename... C>
    RowMapper<T>& registerField(const std::string&, std::function<P(const T&)>, C&&...);

    /*!
     * Register field by setter
     *
     * \tparam P the field type
     * \tparam C the constraints types
     *
     * \param name the field name
     * \param setter the setter
     *
     * \return \c this
     */
    template<typename P, typename... C>
    RowMapper<T>& registerField(const std::string& name, std::function<void(T&, const P&)> setter, C&&...);

    /*!
     * Register field by getter and setter (the setter writes the value)
     *
     * \tparam P the field type
     * \tparam C the constraints types
     *
     * \param name the field name
     * \param setter the setter
     *
     * \return \c this
     */
    template<typename P, typename... C>
    RowMapper<T>& registerField(const std::string& name, std::function<P(const T&)>, std::function<void(T&, const P&)> setter, C&&...);
    // Fields registration -
    // Methods -

  };

}

namespace anch::sql::detail {

  /*! Column of a row which is a value: its index */
  template<typename T>
  struct RowColumn {
    std::size_t index;
    std::string name;
  };

  /*! Column of a described row: its index and its field */
  template<anch::Described T>
  struct RowColumn<T> {
    std::size_t index;
    std::string name;
    const typename anch::sql::RowMapper<T>::Field* field;
  };

}

namespace anch::sql {

  /*!
   * \brief Reader of the rows of a result set: columns are associated with fields once, when it is built
   *
   * Columns which are not fields are ignored, fields which are not columns keep their value. A \ref Readable row is
   * read from the first column.
   *
   * \tparam T the row type
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  template<anch::sql::Row T>
  class RowReader {

    // Attributes +
  private:
    /*! Columns which are read (indices, names and fields of described types) */
    std::vector<anch::sql::detail::RowColumn<T>> _columns;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref RowReader constructor
     *
     * \param result the result set (its columns: SQLite and PostgreSQL know them once the first row has been
     * fetched by \c ResultSet::next )
     *
     * \throw SqlException a \ref Readable row and a result set without column (non fatal)
     */
    explicit RowReader(const ResultSet& result);
    // Constructors -

    // Methods +
  public:
    /*!
     * Read current row
     *
     * \param result the result set (on the row to read)
     * \param row the row to fill
     *
     * \throw SqlException invalid value, \c NULL value of a field (or row) which is not optional (non fatal), database
     * error
     */
    void read(ResultSet& result, T& row) const;

    /*!
     * Read current row
     *
     * \param result the result set (on the row to read)
     *
     * \return the row
     *
     * \throw SqlException invalid value, \c NULL value of a field (or row) which is not optional (non fatal), database
     * error
     */
    T read(ResultSet& result) const;
    // Methods -

  };

  /*!
   * Read current row of a result set in an object (or value): columns are associated with fields by name (see
   * \ref RowMapper ). Use a \ref RowReader to read several rows.
   *
   * \tparam T the row type
   *
   * \param result the result set (on the row to read)
   * \param row the row to fill
   *
   * \throw SqlException invalid value, \c NULL value of a field which is not optional (non fatal), database error
   *
   * \since 0.3
   */
  template<anch::sql::Row T>
  void readRow(ResultSet& result, T& row);

  /*!
   * Read current row of a result set as an object (or value) ( \ref readRow )
   *
   * \tparam T the row type
   *
   * \param result the result set (on the row to read)
   *
   * \return the row
   *
   * \throw SqlException invalid value, \c NULL value of a field which is not optional (non fatal), database error
   *
   * \since 0.3
   */
  template<anch::sql::Row T>
  T rowAs(ResultSet& result);

}

#include "sql/impl/rows.hpp"

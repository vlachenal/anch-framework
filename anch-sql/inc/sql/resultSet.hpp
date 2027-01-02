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

#include <chrono>
#include <concepts>
#include <string>
#include <vector>
#include <sstream>
#include <map>
#include <optional>

#include "sql/sqlException.hpp"
#include "sql/value.hpp"

#include "date/dateFormatter.hpp"
#include "date/date.hpp"
#include "date/dateTime.hpp"
#include "date/time.hpp"
#include "date/offsetTime.hpp"

#ifdef ANCH_UUID
#include "uuid.hpp"
#endif


namespace anch::sql {

  /*!
   * \c std::chrono::system_clock point in time ( \c std::chrono::sys_time<Duration> )
   *
   * \tparam T the type
   *
   * \since 0.3
   */
  template<typename T>
  concept SystemTimePoint = requires { typename T::duration; }
    && std::same_as<T, std::chrono::sys_time<typename T::duration>>;

  class Connection;
  class PreparedStatement;

  /*!
   * \brief SQL result representation
   *
   * The \ref ResultSet has to be used with <tt>while(res.next()) { [...] }</tt>.\n
   * Errors raised by \ref next are reported to the connection which has executed the query (a fatal error
   * invalidates it).\n
   * Field getter is templated. Specializations are included in library. If you need other conversions,
   * you can implement them in your own program.
   *
   * \author Vincent Lachenal
   *
   * \since 0.1
   */
  class ANCH_SQL_EXPORT ResultSet {

    friend class Connection;
    friend class PreparedStatement;

    // Attributes +
  protected:
    /*! Columns names, in order of their indices (set by the driver when it knows them) */
    std::vector<std::string> _columnNames;

  private:
    /*! Connection which has executed the query (errors are reported to it ; \c NULL when unknown) */
    Connection* _connection;

    /*! Prepared statement which has executed the query (\c NULL when none) */
    PreparedStatement* _statement;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref ResultSet default constructor
     */
    ResultSet() noexcept;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref ResultSet destrcutor
     */
    virtual ~ResultSet() noexcept;
    // Destructor -

    // Methods +
    /*!
     * Get field value by index.\n
     * The output parameter will be set only if SQL result is not \c NULL.
     *
     * \tparam T expected type: \c std::string , integers, \c anch::date::Date , \c anch::date::Time ,
     * \c anch::date::OffsetTime ,
     * \c anch::date::DateTime , \c anch::UUID (with \c ANCH_UUID ), \c std::chrono::sys_time , \c double ,
     * \c float , \c bool
     *
     * \param idx the index
     * \param out the result
     *
     * \return \c true if result is NULL, \c false otherwise
     *
     * \throw SqlException any error
     */
    template<typename T>
    bool get(std::size_t idx, T& out);

    /*!
     * Get field value by index as \c std::chrono::system_clock point in time: read as \c anch::date::DateTime ,
     * rounded down to \c T precision.\n
     * The output parameter will be set only if SQL result is not \c NULL.
     *
     * \tparam T expected type ( \c std::chrono::sys_seconds , \c std::chrono::sys_time<std::chrono::milliseconds> , ...)
     *
     * \param idx the index
     * \param out the result
     *
     * \return \c true if result is \c NULL , \c false otherwise
     *
     * \throw SqlException index out of range or invalid timestamp (non fatal), database error
     *
     * \since 0.3
     */
    template<anch::sql::SystemTimePoint T>
    bool get(std::size_t idx, T& out);

    /*!
     * Get field value by field name.\n
     * The output parameter will be set only if SQL result is not \c NULL.
     *
     * \tparam T expected type
     *
     * \param field the field name
     * \param out the result
     *
     * \return \c true if result is NULL, \c false otherwise
     */
    template<typename T>
    bool get(const std::string field, T& out) {
      return get<T>(fieldIndex(field), out);
    }

    /*!
     * Get field value by index.
     *
     * \tparam T expected type: \c std::string , integers, \c anch::date::Date , \c anch::date::Time ,
     * \c anch::date::OffsetTime ,
     * \c anch::date::DateTime , \c anch::UUID (with \c ANCH_UUID ), \c std::chrono::sys_time , \c double ,
     * \c float , \c bool
     *
     * \param idx the index
     *
     * \return the result
     *
     * \throw SqlException any error
     */
    template<typename T>
    std::optional<T> get(std::size_t idx);

    /*!
     * Get field value by index as \c std::chrono::system_clock point in time: read as \c anch::date::DateTime ,
     * rounded down to \c T precision.
     *
     * \tparam T expected type ( \c std::chrono::sys_seconds , \c std::chrono::sys_time<std::chrono::milliseconds> , ...)
     *
     * \param idx the index
     *
     * \return the value, \c std::nullopt if result is \c NULL
     *
     * \throw SqlException index out of range or invalid timestamp (non fatal), database error
     *
     * \since 0.3
     */
    template<anch::sql::SystemTimePoint T>
    std::optional<T> get(std::size_t idx);

    /*!
     * Get field value by field name.
     *
     * \tparam T expected type
     *
     * \param field the field name
     *
     * \return the result
     *
     * \throw SqlException any error
     */
    template<typename T>
    const std::optional<T> get(const std::string field) {
      return get<T>(fieldIndex(field));
    }

    /*!
     * Columns names, in order of their indices (aliases when they are given ; PostgreSQL gives unquoted names in
     * lowercase). Several columns can have the same name (columns of joined tables): \ref columnIndex and \c get
     * by name give the last one. SQLite and PostgreSQL know the columns once the first row has been fetched
     * ( \ref next ).
     *
     * \return the names
     *
     * \since 0.3
     */
    std::vector<std::string> columns() const;

    /*!
     * Column index (the last column of this name)
     *
     * \param name the column name (exact)
     *
     * \return the index, \c std::nullopt when there is no column of this name
     *
     * \since 0.3
     */
    std::optional<std::size_t> columnIndex(const std::string& name) const;

    /*!
     * Retrieve next row
     *
     * \return \c true if next row exists, \c false otherwise
     *
     * \throw SqlException any error
     */
    bool next();

    /*!
     * Number of rows of the current result, when the driver knows it: PostgreSQL reads a whole result at once and
     * knows it once \ref next has been called (after the last row: number of rows of the last result) ; MySQL and
     * SQLite read rows one by one.\n
     * \ref Connection::queryList reserves its vector with it.
     *
     * \return the number of rows, \c std::nullopt when it is not known (before the first call of \ref next , or
     * by drivers which read rows one by one)
     *
     * \since 0.5
     */
    virtual std::optional<std::size_t> rowCount() const noexcept;

  protected:
    /*!
     * Retrieve next row (driver implementation)
     *
     * \return \c true if next row exists, \c false otherwise
     *
     * \throw SqlException any error (with connection status)
     */
    virtual bool fetchNext() = 0;

    /*!
     * Invalidate the prepared statement which has executed the query, if any (see \ref PreparedStatement::invalidate )
     *
     * \since 0.3
     */
    void invalidateStatement() noexcept;

    /*!
     * Retrieve the value of a field of the current row (driver implementation): value of the type read by the
     * native library ( \c std::string when the driver reads text), \c std::monostate for \c NULL .
     * \ref get converts it to the requested type.
     *
     * \param idx the field index (checked by \ref get )
     *
     * \return the value
     *
     * \throw SqlException any error
     *
     * \since 0.4
     */
    virtual anch::sql::Value getValue(std::size_t idx) = 0;

    /*!
     * Retrieve a field of the current row as character string (driver implementation): read by \ref get for
     * \c std::string .\n
     * The default implementation converts the value of \ref getValue . Drivers override it to copy texts without
     * intermediate \c anch::sql::Value .
     *
     * \param idx the field index (checked by \ref get )
     * \param out the result, set only if field is not \c NULL
     *
     * \return \c true if field is \c NULL , \c false otherwise
     *
     * \throw SqlException any error
     *
     * \since 0.4.1
     */
    virtual bool readString(std::size_t idx, std::string& out);

  private:
    /*!
     * Check a field index
     *
     * \param idx the field index
     *
     * \throw SqlException index out of range (non fatal)
     */
    void checkIndex(std::size_t idx) const;

    /*!
     * Index of a field (the last column of this name)
     *
     * \param field the field name
     *
     * \return the index
     *
     * \throw SqlException unknown field (non fatal, with the columns of the result set)
     */
    std::size_t fieldIndex(const std::string& field) const;

    /*!
     * Value of a field of the current row
     *
     * \param idx the field index
     *
     * \return the value
     *
     * \throw SqlException index out of range, or driver error
     */
    anch::sql::Value fieldValue(std::size_t idx);

    /*!
     * Convert value to point in time
     *
     * \param value the value (not \c NULL )
     *
     * \return the point in time
     *
     * \throw SqlException value which is not a point in time (non fatal)
     */
    anch::date::DateTime readTimestamp(const anch::sql::Value& value);

  protected:

    /*!
     * Parse the text of a point in time: read by \ref get for the columns that the driver gives as texts.\n
     * The default implementation reads ISO 8601 texts with an offset ( \c YYYY-MM-DDTHH:MM:SS[.fraction]Z ), and the
     * other ones with \ref getTimestampFormatter (local time). Drivers override it when their database writes points
     * in time in another way.
     *
     * \param text the text
     *
     * \return the point in time
     *
     * \throw std::invalid_argument invalid text
     *
     * \since 0.6
     */
    virtual anch::date::DateTime parseTimestamp(const std::string& text);

    /*!
     * Retrieve SQL timestamp formatter
     *
     * \return the SQL timestamp formatter
     */
    virtual const anch::date::DateFormatter& getTimestampFormatter() = 0;

    /*!
     * Retrieve SQL timestamp formatter
     *
     * \return the SQL timestamp formatter
     */
    const anch::date::DateFormatter& getDefaultTimestampFormatter();
    // Methods -

  };

  // Field conversion specializations +
  /*!
   * Get field value by index as character string.\n
   * The output parameter is set only if SQL result is not \c NULL.
   *
   * \param idx the index
   * \param out the result
   *
   * \return \c true if result is \c NULL , \c false otherwise
   *
   * \throw SqlException index out of range (non fatal), database error
   */
  template<>
  bool
  ResultSet::get<std::string>(std::size_t idx, std::string& out);

  /*!
   * Get field value by index as 64 bits signed integer.\n
   * The output parameter is set only if SQL result is not \c NULL.
   *
   * \param idx the index
   * \param out the result
   *
   * \return \c true if result is \c NULL , \c false otherwise
   *
   * \throw SqlException index out of range or not an integer of this type (non fatal), database error
   */
  template<>
  bool
  ResultSet::get<int64_t>(std::size_t idx, int64_t& out);

  /*!
   * Get field value by index as 32 bits signed integer.\n
   * The output parameter is set only if SQL result is not \c NULL.
   *
   * \param idx the index
   * \param out the result
   *
   * \return \c true if result is \c NULL , \c false otherwise
   *
   * \throw SqlException index out of range or not an integer of this type (non fatal), database error
   */
  template<>
  bool
  ResultSet::get<int32_t>(std::size_t idx, int32_t& out);

  /*!
   * Get field value by index as 16 bits signed integer.\n
   * The output parameter is set only if SQL result is not \c NULL.
   *
   * \param idx the index
   * \param out the result
   *
   * \return \c true if result is \c NULL , \c false otherwise
   *
   * \throw SqlException index out of range or not an integer of this type (non fatal), database error
   */
  template<>
  bool
  ResultSet::get<int16_t>(std::size_t idx, int16_t& out);

  /*!
   * Get field value by index as 64 bits unsigned integer.\n
   * The output parameter is set only if SQL result is not \c NULL.
   *
   * \param idx the index
   * \param out the result
   *
   * \return \c true if result is \c NULL , \c false otherwise
   *
   * \throw SqlException index out of range or not an integer of this type (non fatal), database error
   */
  template<>
  bool
  ResultSet::get<uint64_t>(std::size_t idx, uint64_t& out);

  /*!
   * Get field value by index as 32 bits unsigned integer.\n
   * The output parameter is set only if SQL result is not \c NULL.
   *
   * \param idx the index
   * \param out the result
   *
   * \return \c true if result is \c NULL , \c false otherwise
   *
   * \throw SqlException index out of range or not an integer of this type (non fatal), database error
   */
  template<>
  bool
  ResultSet::get<uint32_t>(std::size_t idx, uint32_t& out);

  /*!
   * Get field value by index as 16 bits unsigned integer.\n
   * The output parameter is set only if SQL result is not \c NULL.
   *
   * \param idx the index
   * \param out the result
   *
   * \return \c true if result is \c NULL , \c false otherwise
   *
   * \throw SqlException index out of range or not an integer of this type (non fatal), database error
   */
  template<>
  bool
  ResultSet::get<uint16_t>(std::size_t idx, uint16_t& out);

  /*!
   * Get field value by index as double precision floating point number (PostgreSQL \c NaN , \c Infinity included).\n
   * The output parameter is set only if SQL result is not \c NULL.
   *
   * \param idx the index
   * \param out the result
   *
   * \return \c true if result is \c NULL , \c false otherwise
   *
   * \throw SqlException index out of range or not a number (non fatal), database error
   *
   * \since 0.3
   */
  template<>
  bool
  ResultSet::get<double>(std::size_t idx, double& out);

  /*!
   * Get field value by index as single precision floating point number.\n
   * The output parameter is set only if SQL result is not \c NULL.
   *
   * \param idx the index
   * \param out the result
   *
   * \return \c true if result is \c NULL , \c false otherwise
   *
   * \throw SqlException index out of range, not a number or too large for \c float (non fatal), database
   * error
   *
   * \since 0.3
   */
  template<>
  bool
  ResultSet::get<float>(std::size_t idx, float& out);

  /*!
   * Get field value by index as boolean ( \c 1 / \c 0 , \c t / \c f , \c true / \c false ).\n
   * The output parameter is set only if SQL result is not \c NULL.
   *
   * \param idx the index
   * \param out the result
   *
   * \return \c true if result is \c NULL , \c false otherwise
   *
   * \throw SqlException index out of range or not a boolean (non fatal), database error
   *
   * \since 0.3
   */
  template<>
  bool
  ResultSet::get<bool>(std::size_t idx, bool& out);

  /*!
   * Get field value by index as calendar day ( \c YYYY-MM-DD ).\n
   * The output parameter is set only if SQL result is not \c NULL.
   *
   * \param idx the index
   * \param out the result
   *
   * \return \c true if result is \c NULL , \c false otherwise
   *
   * \throw SqlException index out of range or invalid date (non fatal), database error
   */
  template<>
  bool
  ResultSet::get<anch::date::Date>(std::size_t idx, anch::date::Date& out);

  /*!
   * Get field value by index as time of day ( \c HH:MM:SS[.fraction] ).\n
   * The output parameter is set only if SQL result is not \c NULL.
   *
   * \param idx the index
   * \param out the result
   *
   * \return \c true if result is \c NULL , \c false otherwise
   *
   * \throw SqlException index out of range or invalid time (non fatal), database error
   */
  template<>
  bool
  ResultSet::get<anch::date::Time>(std::size_t idx, anch::date::Time& out);

  /*!
   * Get field value by index as time of day with offset (RFC 3339 \c full-time ; PostgreSQL offsets without minutes
   * ( \c +01 ) are read, offsets with seconds are truncated to the minute).\n
   * The output parameter is set only if SQL result is not \c NULL.
   *
   * \param idx the index
   * \param out the result
   *
   * \return \c true if result is \c NULL , \c false otherwise
   *
   * \throw SqlException index out of range or invalid time (non fatal), database error
   *
   * \since 0.3
   */
  template<>
  bool
  ResultSet::get<anch::date::OffsetTime>(std::size_t idx, anch::date::OffsetTime& out);

  /*!
   * Get field value by index as point in time: date and time columns, or ISO 8601 texts with an offset. Texts without
   * offset are in UTC with SQLite ( \c YYYY-MM-DD HH:MM:SS[.fraction] ), and in local time with the other databases
   * ( \c YYYY-MM-DD HH:MM:SS.mmm ).\n
   * The output parameter is set only if SQL result is not \c NULL.
   *
   * \param idx the index
   * \param out the result
   *
   * \return \c true if result is \c NULL , \c false otherwise
   *
   * \throw SqlException index out of range or invalid timestamp (non fatal), database error
   */
  template<>
  bool
  ResultSet::get<anch::date::DateTime>(std::size_t idx, anch::date::DateTime& out);

  /*!
   * Get field value by index as binary value (binary values, or the bytes of a text).\n
   * The output parameter is set only if SQL result is not \c NULL.
   *
   * \param idx the index
   * \param out the result
   *
   * \return \c true if result is \c NULL , \c false otherwise
   *
   * \throw SqlException index out of range or value of another type (non fatal), database error
   *
   * \since 0.4
   */
  template<>
  ANCH_SQL_EXPORT bool // std::byte has no visibility: Clang would hide the specialization
  ResultSet::get<anch::sql::Bytes>(std::size_t idx, anch::sql::Bytes& out);

#ifdef ANCH_UUID
  /*!
   * Get field value by index as UUID (canonical form).\n
   * The output parameter is set only if SQL result is not \c NULL.
   *
   * \param idx the index
   * \param out the result
   *
   * \return \c true if result is \c NULL , \c false otherwise
   *
   * \throw SqlException index out of range or invalid UUID (non fatal), database error
   *
   * \since 0.3
   */
  template<>
  bool
  ResultSet::get<anch::UUID>(std::size_t idx, anch::UUID& out);
#endif

  /*!
   * Get field value by index as character string.
   *
   * \param idx the index
   *
   * \return the value, \c std::nullopt if result is \c NULL
   *
   * \throw SqlException index out of range (non fatal), database error
   */
  template<>
  std::optional<std::string>
  ResultSet::get<std::string>(std::size_t idx);

  /*!
   * Get field value by index as 64 bits signed integer.
   *
   * \param idx the index
   *
   * \return the value, \c std::nullopt if result is \c NULL
   *
   * \throw SqlException index out of range or not an integer of this type (non fatal), database error
   */
  template<>
  std::optional<int64_t>
  ResultSet::get<int64_t>(std::size_t idx);

  /*!
   * Get field value by index as 32 bits signed integer.
   *
   * \param idx the index
   *
   * \return the value, \c std::nullopt if result is \c NULL
   *
   * \throw SqlException index out of range or not an integer of this type (non fatal), database error
   */
  template<>
  std::optional<int32_t>
  ResultSet::get<int32_t>(std::size_t idx);

  /*!
   * Get field value by index as 16 bits signed integer.
   *
   * \param idx the index
   *
   * \return the value, \c std::nullopt if result is \c NULL
   *
   * \throw SqlException index out of range or not an integer of this type (non fatal), database error
   */
  template<>
  std::optional<int16_t>
  ResultSet::get<int16_t>(std::size_t idx);

  /*!
   * Get field value by index as 64 bits unsigned integer.
   *
   * \param idx the index
   *
   * \return the value, \c std::nullopt if result is \c NULL
   *
   * \throw SqlException index out of range or not an integer of this type (non fatal), database error
   */
  template<>
  std::optional<uint64_t>
  ResultSet::get<uint64_t>(std::size_t idx);

  /*!
   * Get field value by index as 32 bits unsigned integer.
   *
   * \param idx the index
   *
   * \return the value, \c std::nullopt if result is \c NULL
   *
   * \throw SqlException index out of range or not an integer of this type (non fatal), database error
   */
  template<>
  std::optional<uint32_t>
  ResultSet::get<uint32_t>(std::size_t idx);

  /*!
   * Get field value by index as 16 bits unsigned integer.
   *
   * \param idx the index
   *
   * \return the value, \c std::nullopt if result is \c NULL
   *
   * \throw SqlException index out of range or not an integer of this type (non fatal), database error
   */
  template<>
  std::optional<uint16_t>
  ResultSet::get<uint16_t>(std::size_t idx);

  /*!
   * Get field value by index as double precision floating point number (PostgreSQL \c NaN , \c Infinity included).
   *
   * \param idx the index
   *
   * \return the value, \c std::nullopt if result is \c NULL
   *
   * \throw SqlException index out of range or not a number (non fatal), database error
   *
   * \since 0.3
   */
  template<>
  std::optional<double>
  ResultSet::get<double>(std::size_t idx);

  /*!
   * Get field value by index as single precision floating point number.
   *
   * \param idx the index
   *
   * \return the value, \c std::nullopt if result is \c NULL
   *
   * \throw SqlException index out of range, not a number or too large for \c float (non fatal), database
   * error
   *
   * \since 0.3
   */
  template<>
  std::optional<float>
  ResultSet::get<float>(std::size_t idx);

  /*!
   * Get field value by index as boolean ( \c 1 / \c 0 , \c t / \c f , \c true / \c false ).
   *
   * \param idx the index
   *
   * \return the value, \c std::nullopt if result is \c NULL
   *
   * \throw SqlException index out of range or not a boolean (non fatal), database error
   *
   * \since 0.3
   */
  template<>
  std::optional<bool>
  ResultSet::get<bool>(std::size_t idx);

  /*!
   * Get field value by index as calendar day ( \c YYYY-MM-DD ).
   *
   * \param idx the index
   *
   * \return the value, \c std::nullopt if result is \c NULL
   *
   * \throw SqlException index out of range or invalid date (non fatal), database error
   */
  template<>
  std::optional<anch::date::Date>
  ResultSet::get<anch::date::Date>(std::size_t idx);

  /*!
   * Get field value by index as time of day ( \c HH:MM:SS[.fraction] ).
   *
   * \param idx the index
   *
   * \return the value, \c std::nullopt if result is \c NULL
   *
   * \throw SqlException index out of range or invalid time (non fatal), database error
   */
  template<>
  std::optional<anch::date::Time>
  ResultSet::get<anch::date::Time>(std::size_t idx);

  /*!
   * Get field value by index as time of day with offset (RFC 3339 \c full-time ; PostgreSQL offsets without minutes
   * ( \c +01 ) are read, offsets with seconds are truncated to the minute).
   *
   * \param idx the index
   *
   * \return the value, \c std::nullopt if result is \c NULL
   *
   * \throw SqlException index out of range or invalid time (non fatal), database error
   *
   * \since 0.3
   */
  template<>
  std::optional<anch::date::OffsetTime>
  ResultSet::get<anch::date::OffsetTime>(std::size_t idx);

  /*!
   * Get field value by index as point in time: date and time columns, or ISO 8601 texts with an offset. Texts without
   * offset are in UTC with SQLite ( \c YYYY-MM-DD HH:MM:SS[.fraction] ), and in local time with the other databases
   * ( \c YYYY-MM-DD HH:MM:SS.mmm ).
   *
   * \param idx the index
   *
   * \return the value, \c std::nullopt if result is \c NULL
   *
   * \throw SqlException index out of range or invalid timestamp (non fatal), database error
   */
  template<>
  std::optional<anch::date::DateTime>
  ResultSet::get<anch::date::DateTime>(std::size_t idx);

  /*!
   * Get field value by index as binary value (binary values, or the bytes of a text).
   *
   * \param idx the index
   *
   * \return the value, \c std::nullopt if result is \c NULL
   *
   * \throw SqlException index out of range or value of another type (non fatal), database error
   *
   * \since 0.4
   */
  template<>
  ANCH_SQL_EXPORT std::optional<anch::sql::Bytes> // std::byte has no visibility: Clang would hide the specialization
  ResultSet::get<anch::sql::Bytes>(std::size_t idx);

#ifdef ANCH_UUID
  /*!
   * Get field value by index as UUID (canonical form).
   *
   * \param idx the index
   *
   * \return the value, \c std::nullopt if result is \c NULL
   *
   * \throw SqlException index out of range or invalid UUID (non fatal), database error
   *
   * \since 0.3
   */
  template<>
  std::optional<anch::UUID>
  ResultSet::get<anch::UUID>(std::size_t idx);
#endif
  // Field conversion specializations -

}  // anch::sql

#include "sql/impl/resultSet.hpp"

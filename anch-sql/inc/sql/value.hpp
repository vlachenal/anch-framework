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
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "date/date.hpp"
#include "date/dateTime.hpp"
#include "date/time.hpp"
#include "date/offsetTime.hpp"

#ifdef ANCH_UUID
#include "uuid.hpp"
#endif

namespace anch::sql {

  /*!
   * Binary value ( \c BLOB , \c BYTEA , \c BINARY )
   *
   * \since 0.4
   */
  using Bytes = std::vector<std::byte>;

  /*!
   * \brief SQL value: parameter bound to a prepared statement, or column value of a result set
   *
   * \c std::monostate is SQL \c NULL . Integers are 64 bits values (signed or not), floating point numbers are
   * \c double . Drivers bind and read the values with the types of their native library when they can, and as text
   * otherwise ( \ref toText ).
   *
   * \since 0.4
   */
  using Value = std::variant<std::monostate,
			     bool,
			     int64_t,
			     uint64_t,
			     double,
			     std::string,
			     anch::sql::Bytes,
			     anch::date::Date,
			     anch::date::Time,
			     anch::date::OffsetTime,
			     anch::date::DateTime
#ifdef ANCH_UUID
			     , anch::UUID
#endif
			     >;

  /*!
   * Check if value is SQL \c NULL
   *
   * \param value the value
   *
   * \return \c true for \c NULL
   *
   * \since 0.4
   */
  inline bool
  isNull(const anch::sql::Value& value) noexcept {
    return std::holds_alternative<std::monostate>(value);
  }

  /*!
   * Text of a value: booleans are \c 1 / \c 0 , dates \c YYYY-MM-DD , times \c HH:MM:SS[.fraction] (with their
   * offset), date times ISO 8601 in UTC with microseconds ( \c YYYY-MM-DDTHH:MM:SS.ffffffZ ), UUID in canonical
   * form and binary values their bytes
   *
   * \param value the value
   *
   * \return the text, \c std::nullopt for \c NULL
   *
   * \since 0.4
   */
  ANCH_SQL_EXPORT std::optional<std::string> toText(const anch::sql::Value& value);

  /*!
   * Name of the type of a value (error messages: \c NULL , \c bool , \c int64_t , \c string , ...)
   *
   * \param value the value
   *
   * \return the type name
   *
   * \since 0.4
   */
  ANCH_SQL_EXPORT const char* typeName(const anch::sql::Value& value) noexcept;

}

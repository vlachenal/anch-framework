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

// Operations on JSON values which can be stopped, and their writing in messages (internal to anch-oas)

#include <cstddef>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>

#include "json/value.hpp"

#include "oas/detail/validation/work.hpp"

namespace anch::oas::detail::validation {

  /*!
   * Compare two values: same result as the operator of \c anch::json::Value
   *
   * \param left the first value
   * \param right the second value
   * \param work the work of the validation
   *
   * \return \c true when they are equal
   *
   * \throw Stopped the deadline is passed
   */
  bool equal(const anch::json::Value& left, const anch::json::Value& right, Work& work);

  /*!
   * Hash a value: equal values have the same hash
   *
   * \param value the value
   * \param work the work of the validation
   *
   * \return the hash
   *
   * \throw Stopped the deadline is passed
   */
  std::size_t hash(const anch::json::Value& value, Work& work);

  /*!
   * Type of a value
   *
   * \param value the value
   *
   * \return the most precise name of its type in the schemas: \c integer for a number without fractional part
   */
  std::string_view typeOf(const anch::json::Value& value) noexcept;

  /*!
   * Check if a value has the type of a schema
   *
   * \param type the type of a value ( \ref typeOf )
   * \param name the name of a type in a schema
   *
   * \return \c true when it is this type ; no value for an unknown name ( \c file in Swagger 2.0)
   */
  std::optional<bool> isType(std::string_view type, std::string_view name) noexcept;

  /*! Maximum number of bytes of a value, of a name or of a pattern in a message */
  constexpr std::size_t MAX_TEXT = 60;

  /*!
   * Shorten a text
   *
   * \param text the text (UTF-8)
   * \param max the maximum number of bytes
   *
   * \return the text, which ends with \c ... when it is cut
   */
  std::string shorten(std::string_view text, std::size_t max = MAX_TEXT);

  /*!
   * Write a value in a message
   *
   * \param value the value
   *
   * \return its JSON text, shortened: <tt>[...]</tt> for an array, <tt>{...}</tt> for an object
   */
  std::string describe(const anch::json::Value& value);

  /*!
   * Write values in a message
   *
   * \tparam R the type of the list of values
   * \tparam W the type of the function which writes a value
   *
   * \param values the values: only the first ones are written
   * \param separator the separator
   * \param write the function which writes a value
   *
   * \return the texts of the values
   */
  template<std::ranges::random_access_range R, typename W>
  std::string
  join(const R& values, std::string_view separator, W&& write) {
    constexpr std::size_t MAX_VALUES = 8;
    std::string res;
    for(std::size_t i = 0 ; i < values.size() && i < MAX_VALUES ; ++i) {
      res += ((i == 0) ? std::string_view() : separator);
      res += write(values[i]);
    }
    return (values.size() > MAX_VALUES) ? res.append(separator).append("...") : res;
  }

}  // anch::oas::detail::validation

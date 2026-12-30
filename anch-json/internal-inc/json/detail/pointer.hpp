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

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

/*!
 * JSON Pointer (RFC 6901): reference tokens, each one is written after a \c /
 */
namespace anch::json::detail {

  /*!
   * Append the reference token of a field to a JSON Pointer
   *
   * \param pointer the JSON Pointer
   * \param name the name of the field ( \c ~ is written \c ~0 and \c / is written \c ~1 )
   */
  void appendField(std::string& pointer, std::string_view name);

  /*!
   * Append the reference token of an array item to a JSON Pointer
   *
   * \param pointer the JSON Pointer
   * \param index the index of the item
   */
  void appendIndex(std::string& pointer, std::size_t index);

  /*!
   * Read the reference token of a field
   *
   * \param token the reference token
   *
   * \return the name of the field, empty when the token is not valid
   */
  std::optional<std::string> readField(std::string_view token);

  /*!
   * Read the reference token of an array item
   *
   * \param token the reference token
   *
   * \return the index of the item, empty when the token is not an index
   */
  std::optional<std::size_t> readIndex(std::string_view token) noexcept;

}  // anch::json::detail

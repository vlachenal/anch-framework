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

// Keywords of the schemas (internal to anch-oas)

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "json/value.hpp"

namespace anch::oas::detail::validation {

  /*!
   * \brief Keyword of the schemas of OpenAPI 3.0 and 3.1 and of Swagger 2.0 which has an effect on the validation
   */
  enum class Keyword : uint8_t {
    // References
    REF, DYNAMIC_REF,
    // Any value
    TYPE, NULLABLE, X_NULLABLE, ENUM, CONST,
    // Strings
    MIN_LENGTH, MAX_LENGTH, PATTERN, FORMAT,
    // Numbers
    MINIMUM, MAXIMUM, EXCLUSIVE_MINIMUM, EXCLUSIVE_MAXIMUM, MULTIPLE_OF,
    // Arrays
    MIN_ITEMS, MAX_ITEMS, UNIQUE_ITEMS, PREFIX_ITEMS, ITEMS, CONTAINS, MIN_CONTAINS, MAX_CONTAINS, UNEVALUATED_ITEMS,
    // Objects
    MIN_PROPERTIES, MAX_PROPERTIES, REQUIRED, PROPERTIES, PATTERN_PROPERTIES, ADDITIONAL_PROPERTIES, PROPERTY_NAMES,
    DEPENDENT_REQUIRED, DEPENDENT_SCHEMAS, UNEVALUATED_PROPERTIES,
    // Choices
    ALL_OF, ANY_OF, ONE_OF, DISCRIMINATOR, NOT, IF, THEN, ELSE
  };

  /*! Number of keywords */
  constexpr std::size_t KEYWORDS = static_cast<std::size_t>(Keyword::ELSE) + 1;

  /*!
   * Name of a keyword
   *
   * \param keyword the keyword
   *
   * \return its name in the schemas
   */
  std::string_view nameOf(Keyword keyword) noexcept;

  /*!
   * \brief Keywords of a schema
   *
   * A keyword whose value does not have the expected type is ignored.
   */
  class Keywords {

    // Attributes +
  private:
    /*! Values of the keywords, \c nullptr for the ones which are absent */
    std::array<const anch::json::Value*, KEYWORDS> _values;

    /*! A keyword has been ignored */
    bool _malformed;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Keywords constructor
     *
     * \param schema the schema
     */
    explicit Keywords(const anch::json::Object& schema) noexcept;
    // Constructors -

    // Accessors +
  public:
    /*!
     * Check if a keyword has been ignored
     *
     * \return \c true when the value of a keyword does not have the expected type
     */
    bool
    malformed() const noexcept {
      return _malformed;
    }

    /*!
     * Value of a keyword
     *
     * \param keyword the keyword
     *
     * \return the value, \c nullptr when the keyword is absent
     */
    const anch::json::Value*
    find(Keyword keyword) const noexcept {
      return _values[static_cast<std::size_t>(keyword)];
    }

    /*!
     * Check a boolean keyword
     *
     * \param keyword the keyword
     *
     * \return \c true when its value is \c true
     */
    bool
    isTrue(Keyword keyword) const noexcept {
      const anch::json::Value* const value = find(keyword);
      return value != nullptr && value->boolean() != nullptr && *value->boolean();
    }

    /*!
     * Value of a number keyword
     *
     * \param keyword the keyword
     *
     * \return the number, \c nullptr when the keyword is absent or has another type
     */
    const anch::json::Number*
    number(Keyword keyword) const noexcept {
      const anch::json::Value* const value = find(keyword);
      return (value != nullptr) ? value->number() : nullptr;
    }

    /*!
     * Value of a string keyword
     *
     * \param keyword the keyword
     *
     * \return the string, \c nullptr when the keyword is absent or has another type
     */
    const std::string*
    text(Keyword keyword) const noexcept {
      const anch::json::Value* const value = find(keyword);
      return (value != nullptr) ? value->text() : nullptr;
    }

    /*!
     * Value of an array keyword
     *
     * \param keyword the keyword
     *
     * \return the items, \c nullptr when the keyword is absent or has another type
     */
    const anch::json::Array*
    array(Keyword keyword) const noexcept {
      const anch::json::Value* const value = find(keyword);
      return (value != nullptr) ? value->array() : nullptr;
    }

    /*!
     * Value of an object keyword
     *
     * \param keyword the keyword
     *
     * \return the object, \c nullptr when the keyword is absent or has another type
     */
    const anch::json::Object*
    object(Keyword keyword) const noexcept {
      const anch::json::Value* const value = find(keyword);
      return (value != nullptr) ? value->object() : nullptr;
    }
    // Accessors -

  };

}  // anch::oas::detail::validation

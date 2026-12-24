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

#include "anch-yaml-export.hpp"

#include <cstddef>
#include <exception>
#include <string>
#include <string_view>

namespace anch::yaml {

  /*!
   * \brief YAML error code (same values as the anch-json ones, \c anch::json::ErrorCode , completed with
   * \c DUPLICATED_FIELD and \c UNSUPPORTED )
   *
   * \since 0.5
   */
  enum class ErrorCode {
    /*! Invalid YAML: syntax, indentation, invalid character, unknown anchor, value which does not match its tag, ... */
    INVALID_FORMAT = 0,

    /*! Unexpected field */
    UNEXPECTED_FIELD,

    /*! Limit reached: depth or aliases expansion */
    POTENTIAL_OVERFLOW,

    /*! Required field is missing */
    MISSING_FIELD,

    /*! Value does not respect a field constraint */
    CONSTRAINT_VIOLATION,

    /*! Input is larger than \c max_payload option */
    PAYLOAD_TOO_LARGE,

    /*! An object has two fields with the same name */
    DUPLICATED_FIELD,

    /*! Valid YAML which is not supported: object or array used as a field name, refused YAML version, and what JSON
     * does not have ( \c toJson ): infinite numbers, \c .nan , several documents */
    UNSUPPORTED,

    /*! Unexpected error code */
    UNKNOWN = 9999
  };

  /*!
   * \brief YAML reading error, with its position
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_YAML_EXPORT MappingError: public std::exception {

    // Attributes +
  private:
    /*! Error code */
    anch::yaml::ErrorCode _code;

    /*! Line of the error (from 1) */
    std::size_t _line;

    /*! Column of the error (characters, from 1) */
    std::size_t _column;

    /*! Error message */
    std::string _message;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref MappingError constructor
     *
     * \param code the error code
     * \param message the error message
     * \param line the line of the error
     * \param column the column of the error
     */
    MappingError(anch::yaml::ErrorCode code, std::string_view message, std::size_t line, std::size_t column);
    // Constructors -

    // Methods +
  public:
    /*!
     * Error message: \c "line <line>, column <column>: <message>" . The texts of the document which are in the
     * message (field name, anchor, ...) are truncated, and their control characters are escaped.
     *
     * \return the message
     */
    const char* what() const noexcept override;
    // Methods -

    // Accessors +
  public:
    /*!
     * Error code getter
     *
     * \return the error code
     */
    anch::yaml::ErrorCode getErrorCode() const noexcept;

    /*!
     * Line getter
     *
     * \return the line of the error (from 1)
     */
    std::size_t getLine() const noexcept;

    /*!
     * Column getter
     *
     * \return the column of the error (characters, from 1)
     */
    std::size_t getColumn() const noexcept;
    // Accessors -

  };

}  // anch::yaml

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

#include "anch-xml-export.hpp"

#include <cstddef>
#include <exception>
#include <string>
#include <string_view>

namespace anch::xml {

  /*!
   * \brief XML error code (same values as the anch-json ones, \c anch::json::ErrorCode )
   *
   * \since 0.4
   */
  enum class ErrorCode {
    /*! Invalid XML (not well-formed, DTD, unsupported encoding, invalid character, ...) */
    INVALID_FORMAT = 0,

    /*! Unexpected element or attribute */
    UNEXPECTED_FIELD,

    /*! Limit reached: depth, name size, attributes count or text size */
    POTENTIAL_OVERFLOW,

    /*! Required element or attribute is missing */
    MISSING_FIELD,

    /*! Value does not respect a field constraint */
    CONSTRAINT_VIOLATION,

    /*! Input stream is larger than \c max_payload option */
    PAYLOAD_TOO_LARGE,

    /*! Unexpected error code */
    UNKNOWN = 9999
  };

  /*!
   * \brief XML error: reading (with its position) or writing
   *
   * \author Vincent Lachenal
   *
   * \since 0.4
   */
  class ANCH_XML_EXPORT MappingError: public std::exception {

    // Attributes +
  private:
    /*! Error code */
    anch::xml::ErrorCode _code;

    /*! Line of the error (from 1, \c 0 when the error is not a reading one) */
    std::size_t _line;

    /*! Column of the error (characters, from 1) */
    std::size_t _column;

    /*! Error message, without position nor path */
    std::string _detail;

    /*! XPath of the value in error (objects mapping), empty when unknown */
    std::string _path;

    /*! Error message */
    std::string _message;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref MappingError constructor (writing error)
     *
     * \param code the error code
     * \param message the error message
     */
    MappingError(anch::xml::ErrorCode code, std::string_view message);

    /*!
     * \ref MappingError constructor (reading error)
     *
     * \param code the error code
     * \param message the error message
     * \param line the line of the error
     * \param column the column of the error
     */
    MappingError(anch::xml::ErrorCode code, std::string_view message, std::size_t line, std::size_t column);
    // Constructors -

    // Methods +
  public:
    /*!
     * Error message: \c "line <line>, column <column>: <path>: <message>" ; the position is given for reading
     * errors, the path for objects mapping errors
     *
     * \return the message
     */
    const char* what() const noexcept override;

    /*!
     * Prepend an element (or an attribute, <tt>\@name</tt> ) to the path
     *
     * \param name the element name, or <tt>\@</tt> and the attribute name
     */
    void prependField(std::string_view name);

    /*!
     * Prepend the index of a repeated element to the path (applied to the element prepended next)
     *
     * \param index the index (from 1, as XPath)
     */
    void prependIndex(std::size_t index);

    /*!
     * Prepend the key of a map entry to the path
     *
     * \param key the key
     */
    void prependKey(std::string_view key);

  private:
    /*!
     * Compute the message
     */
    void computeMessage();
    // Methods -

    // Accessors +
  public:
    /*!
     * Error code getter
     *
     * \return the error code
     */
    anch::xml::ErrorCode getErrorCode() const noexcept;

    /*!
     * Line getter
     *
     * \return the line of the error (from 1), \c 0 for a writing error
     */
    std::size_t getLine() const noexcept;

    /*!
     * Column getter
     *
     * \return the column of the error (characters, from 1), \c 0 for a writing error
     */
    std::size_t getColumn() const noexcept;

    /*!
     * Path getter: XPath of the value in error ( \c /pet/tag[2] , <tt>/pet/\@id</tt> ), empty when unknown
     *
     * \return the path
     */
    const std::string& getPath() const noexcept;
    // Accessors -

  };

}  // anch::xml

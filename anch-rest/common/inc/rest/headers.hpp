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

#include "anch-rest-common-export.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anch::rest {

  /*!
   * Case insensitive (ASCII) string comparison for header names
   *
   * \author Vincent Lachenal
   *
   * \since 0.2
   */
  struct ANCH_REST_COMMON_EXPORT CaseInsensitiveLess {
    /*! Allow lookup with \c std::string_view */
    using is_transparent = void;

    /*!
     * Compare strings ignoring case
     *
     * \param left the left string
     * \param right the right string
     *
     * \return \c true when \c left is lower than \c right
     */
    bool operator()(std::string_view left, std::string_view right) const noexcept;
  };

  /*!
   * Compare strings ignoring case (ASCII): header names, authentication schemes, ...
   *
   * \param left the first string
   * \param right the second string
   *
   * \return \c true when strings are equal
   *
   * \since 0.5
   */
  ANCH_REST_COMMON_EXPORT bool equalsIgnoreCase(std::string_view left, std::string_view right) noexcept;

  /*!
   * HTTP headers.\n
   * Header fields (name and value) are kept in insertion order: a header with several values has one field by value.
   * Header names are case insensitive. Fields are iterated in order:
   * \snippet{trimleft} anch-rest/examples/server.cpp headers
   *
   * \author Vincent Lachenal
   *
   * \since 0.2
   */
  class ANCH_REST_COMMON_EXPORT Headers {

  public:
    /*!
     * Header field
     *
     * \since 0.5
     */
    struct Field {
      /*! Name */
      std::string name;

      /*! Value */
      std::string value;
    };

    /*!
     * Field iterator
     *
     * \since 0.5
     */
    using const_iterator = std::vector<Field>::const_iterator;

    // Attributes +
  private:
    /*! Fields, in insertion order */
    std::vector<Field> _fields;
    // Attributes -

    // Methods +
  public:
    /*!
     * Add a value to header (a field at the end)
     *
     * \param name the header name
     * \param value the value to add
     */
    void add(std::string_view name, std::string_view value);

    /*!
     * Set header value: the first field of the header gets the value and the others are removed (a field is added at
     * the end when header is not set)
     *
     * \param name the header name
     * \param value the value
     */
    void set(std::string_view name, std::string_view value);

    /*!
     * Remove header (every value)
     *
     * \param name the header name
     *
     * \return \c true when header has been removed
     */
    bool remove(std::string_view name);

    /*!
     * Check if header is set
     *
     * \param name the header name
     *
     * \return \c true when header is set
     */
    bool has(std::string_view name) const noexcept;

    /*!
     * Get header first value
     *
     * \param name the header name
     *
     * \return the first value, empty when header is not set
     */
    std::optional<std::string_view> get(std::string_view name) const noexcept;

    /*!
     * Get header values
     *
     * \param name the header name
     *
     * \return the values in order (empty when header is not set), valid until headers are modified
     */
    std::vector<std::string_view> getAll(std::string_view name) const;

    /*!
     * Get the number of values of a header
     *
     * \param name the header name
     *
     * \return the number of values, \c 0 when header is not set
     *
     * \since 0.5
     */
    std::size_t count(std::string_view name) const noexcept;

    /*!
     * Get header values joined with \c ", "
     *
     * \param name the header name
     *
     * \return the values, empty when header is not set
     */
    std::optional<std::string> format(std::string_view name) const;

    /*!
     * Reserve memory for fields
     *
     * \param count the number of fields
     *
     * \since 0.5
     */
    void reserve(std::size_t count);

    /*!
     * Get the number of fields (a header with several values has one field by value)
     *
     * \return the number of fields
     */
    std::size_t size() const noexcept;

    /*!
     * Check if there is no header
     *
     * \return \c true when there is no header
     */
    bool empty() const noexcept;

    /*!
     * Iterate over fields, in order
     *
     * \return the first field iterator
     */
    const_iterator begin() const noexcept;

    /*!
     * Iterate over fields, in order
     *
     * \return the end iterator
     */
    const_iterator end() const noexcept;

    /*!
     * Equality operator: same fields in the same order (names are compared case insensitively)
     *
     * \param other the headers to compare
     *
     * \return \c true when headers are equal
     */
    bool operator==(const Headers& other) const noexcept;
    // Methods -

  };

}

namespace anch::rest::header {

  /*! \c Accept header */
  inline constexpr std::string_view ACCEPT = "Accept";
  /*! \c Access-Control-Allow-Credentials header (CORS) */
  inline constexpr std::string_view ACCESS_CONTROL_ALLOW_CREDENTIALS = "Access-Control-Allow-Credentials";
  /*! \c Access-Control-Allow-Headers header (CORS) */
  inline constexpr std::string_view ACCESS_CONTROL_ALLOW_HEADERS = "Access-Control-Allow-Headers";
  /*! \c Access-Control-Allow-Methods header (CORS) */
  inline constexpr std::string_view ACCESS_CONTROL_ALLOW_METHODS = "Access-Control-Allow-Methods";
  /*! \c Access-Control-Allow-Origin header (CORS) */
  inline constexpr std::string_view ACCESS_CONTROL_ALLOW_ORIGIN = "Access-Control-Allow-Origin";
  /*! \c Access-Control-Expose-Headers header (CORS) */
  inline constexpr std::string_view ACCESS_CONTROL_EXPOSE_HEADERS = "Access-Control-Expose-Headers";
  /*! \c Access-Control-Max-Age header (CORS) */
  inline constexpr std::string_view ACCESS_CONTROL_MAX_AGE = "Access-Control-Max-Age";
  /*! \c Access-Control-Request-Headers header (CORS) */
  inline constexpr std::string_view ACCESS_CONTROL_REQUEST_HEADERS = "Access-Control-Request-Headers";
  /*! \c Access-Control-Request-Method header (CORS) */
  inline constexpr std::string_view ACCESS_CONTROL_REQUEST_METHOD = "Access-Control-Request-Method";
  /*! \c Allow header */
  inline constexpr std::string_view ALLOW = "Allow";
  /*! \c Authorization header */
  inline constexpr std::string_view AUTHORIZATION = "Authorization";
  /*! \c Cache-Control header */
  inline constexpr std::string_view CACHE_CONTROL = "Cache-Control";
  /*! \c Content-Disposition header */
  inline constexpr std::string_view CONTENT_DISPOSITION = "Content-Disposition";
  /*! \c Content-Length header */
  inline constexpr std::string_view CONTENT_LENGTH = "Content-Length";
  /*! \c Content-Type header */
  inline constexpr std::string_view CONTENT_TYPE = "Content-Type";
  /*! \c Cookie header
   *
   * \since 0.5 */
  inline constexpr std::string_view COOKIE = "Cookie";
  /*! \c ETag header */
  inline constexpr std::string_view ETAG = "ETag";
  /*! \c Location header */
  inline constexpr std::string_view LOCATION = "Location";
  /*! \c Origin header */
  inline constexpr std::string_view ORIGIN = "Origin";
  /*! \c Set-Cookie header
   *
   * \since 0.5 */
  inline constexpr std::string_view SET_COOKIE = "Set-Cookie";
  /*! \c User-Agent header */
  inline constexpr std::string_view USER_AGENT = "User-Agent";
  /*! \c Vary header */
  inline constexpr std::string_view VARY = "Vary";
  /*! \c WWW-Authenticate header */
  inline constexpr std::string_view WWW_AUTHENTICATE = "WWW-Authenticate";
  /*! \c X-Correlation-ID header */
  inline constexpr std::string_view X_CORRELATION_ID = "X-Correlation-ID";
  /*! \c X-Request-ID header */
  inline constexpr std::string_view X_REQUEST_ID = "X-Request-ID";

}

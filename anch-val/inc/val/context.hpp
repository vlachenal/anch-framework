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

#include "anch-val-export.hpp"

#include <cstddef>
#include <iosfwd>
#include <string>
#include <string_view>
#include <variant>
#include <vector>


namespace anch::val {

  /*!
   * \brief Path of a value from the root value (validation violations): segments are field names or map keys and
   * collection items indexes. Formats format it their way (JSON Pointer with \ref pointer , XPath for XML, ...).
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_VAL_EXPORT Path {
  public:
    /*! Path segment: field name or map key, or collection item index */
    using Segment = std::variant<std::string, std::size_t>;

    // Attributes +
  private:
    /*! Segments, from the root value */
    std::vector<Segment> _segments;
    // Attributes -

    // Constructors +
  public:
    /*! Root value path */
    Path() = default;

    /*!
     * \ref Path constructor
     *
     * \param segments the segments, from the root value
     */
    explicit Path(std::vector<Segment> segments);
    // Constructors -

    // Methods +
  public:
    /*!
     * Segments getter
     *
     * \return the segments, from the root value
     */
    const std::vector<Segment>& segments() const noexcept;

    /*!
     * Check if path is the root value one
     *
     * \return \c true for the root value
     */
    bool empty() const noexcept;

    /*!
     * Format path as a JSON Pointer (RFC 6901): \c /pets/1/name , empty for the root value ( \c ~ and \c / are
     * escaped)
     *
     * \return the JSON Pointer
     */
    std::string pointer() const;

    /*!
     * Compare paths
     *
     * \param other the other path
     *
     * \return \c true when segments are equal
     */
    bool operator==(const Path& other) const = default;
    // Methods -
  };

  /*!
   * Write path as a JSON Pointer
   *
   * \param out the output stream
   * \param path the path
   *
   * \return the output stream
   */
  ANCH_VAL_EXPORT std::ostream& operator<<(std::ostream& out, const anch::val::Path& path);

  /*!
   * \brief Constraint violation found by a validation (see \ref anch::val::ValidationContext )
   *
   * \author Vincent Lachenal
   *
   * \since 0.2
   */
  struct ANCH_VAL_EXPORT Violation {
    /*! Path of the value (segments: each format formats it, \c pointer() for a JSON Pointer) */
    anch::val::Path path;

    /*! Violation message */
    std::string message;
  };

  /*!
   * \brief Validation context
   *
   * Context used by validations ( \c anch::val::validate ) : it keeps the path of the checked value and collects violations.
   *
   * \author Vincent Lachenal
   *
   * \since 0.2
   */
  class ANCH_VAL_EXPORT ValidationContext {

    // Attributes +
  private:
    /*! Current path segments */
    std::vector<anch::val::Path::Segment> _path;

    /*! Violations */
    std::vector<anch::val::Violation> _violations;
    // Attributes -

    // Methods +
  public:
    /*!
     * Enter object field or map entry
     *
     * \param field the field name or map key
     */
    void enter(std::string_view field);

    /*!
     * Enter array item
     *
     * \param index the item index
     */
    void enter(std::size_t index);

    /*!
     * Leave the current field or item
     */
    void leave();

    /*!
     * Add violation on the current value
     *
     * \param message the violation message
     */
    void add(const std::string& message);

    /*!
     * Collected violations getter
     *
     * \return the violations
     */
    std::vector<anch::val::Violation>& violations();
    // Methods -

  };

  /*!
   * \brief Context in which constraints are checked
   *
   * Formats specialize it for their contexts (anch-json: reader and writer contexts) ; anch-val specializes it for
   * \ref anch::val::ValidationContext . A specialization defines:
   * - <tt>static bool enabled(const X& context)</tt> : constraints have to be checked (format options) ;
   * - <tt>static void violation(X& context, const std::string& message)</tt> : report a violation on the current value
   *   (a format raises its error, a validation collects violations and goes on) ;
   * - <tt>template<typename F> static void item(X& context, std::string_view key, F&& check)</tt> and
   *   <tt>template<typename F> static void item(X& context, std::size_t index, F&& check)</tt> : check a map value
   *   or a collection item (\ref anch::val::Items ), the key or the index is part of the violation path.
   *
   * \tparam X the context type
   *
   * \since 0.3
   */
  template<typename X>
  struct CheckContext;

}  // anch::val

#include "val/impl/context.hpp"

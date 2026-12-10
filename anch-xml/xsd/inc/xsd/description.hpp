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

#include "anch-xsd-export.hpp"

#include <concepts>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "xml/xml.hpp"
#include "xsd/schema.hpp"

namespace anch::xsd {

  /*!
   * \brief Kind of a built-in type: the facets it accepts
   * \since 0.4
   */
  enum class SimpleKind {
    /*! Strings (and \c token , UUID): length facets */
    STRING,

    /*! Booleans: no enumeration */
    BOOLEAN,

    /*! Integers: bounds and digits */
    DECIMAL,

    /*! Floating point numbers: bounds */
    FLOAT,

    /*! Dates and times */
    DATE
  };

  /*!
   * \brief Description of a scalar value: built-in type and facets of its constraints
   *
   * Constraints which are not expressed by facets are kept as notes: they are written as \c xs:annotation and
   * reported in \ref Generated::warnings .
   *
   * \since 0.4
   */
  struct ANCH_XSD_EXPORT SimpleDescription {
    // Attributes +
    /*! Built-in type (local name in the XML schema namespace) */
    std::string builtin = "string";

    /*! Kind of the built-in type */
    anch::xsd::SimpleKind kind = anch::xsd::SimpleKind::STRING;

    /*! Facets (first pattern only) */
    anch::xsd::Facets facets;

    /*! Other patterns (each one restricts the type again) */
    std::vector<std::string> patterns;

    /*! Constraints which are not facets */
    std::vector<std::string> notes;
    // Attributes -

    // Methods +
    /*!
     * Add an XSD pattern (the type is restricted again when it already has one)
     * \param pattern the XSD pattern
     */
    void addPattern(const std::string& pattern);

    /*!
     * Minimum length of strings
     * \param value the length (Unicode code points)
     */
    void minLength(std::size_t value);

    /*!
     * Maximum length of strings
     * \param value the length (Unicode code points)
     */
    void maxLength(std::size_t value);

    /*!
     * Length of strings
     * \param value the length (Unicode code points)
     */
    void length(std::size_t value);

    /*!
     * Pattern
     * \param source the pattern
     * \param xsd XSD pattern (facet), ECMAScript pattern otherwise (note)
     */
    void pattern(const std::string& source, bool xsd);

    /*!
     * Minimum of numbers
     * \tparam N the bound type
     * \param value the bound
     * \param exclusive exclusive bound
     */
    template<typename N>
    requires std::integral<N> || std::floating_point<N>
    void minimum(N value, bool exclusive);

    /*!
     * Maximum of numbers
     * \tparam N the bound type
     * \param value the bound
     * \param exclusive exclusive bound
     */
    template<typename N>
    requires std::integral<N> || std::floating_point<N>
    void maximum(N value, bool exclusive);

    /*!
     * Allowed values (enumeration, except for booleans)
     * \param values the lexical forms of the values
     */
    void allowed(std::vector<std::string> values);

    /*!
     * Maximum number of digits of integers
     * \param value the number of digits
     */
    void totalDigits(std::size_t value);

    /*!
     * Maximum number of fraction digits of integers
     * \param value the number of digits
     */
    void fractionDigits(std::size_t value);

    /*!
     * Format of strings: \c uuid is a pattern, other formats are notes
     * \param name the format name
     */
    void format(const std::string& name);

    /*!
     * Add a constraint which is not expressed by a facet
     * \param note the constraint description
     */
    void note(std::string note);

    /*!
     * Build the type
     * \return a built-in type or an anonymous restriction
     */
    anch::xsd::TypeRef build() const;

  private:
    /*!
     * Facets of a bound
     * \param value the bound
     * \param exclusive exclusive bound
     * \param minimum minimum or maximum
     */
    template<typename N>
    void bound(N value, bool exclusive, bool minimum);

    /*!
     * Set a bound facet
     * \param text the lexical form of the bound, \c std::nullopt when it can not be a facet of the type
     * \param exclusive exclusive bound
     * \param minimum minimum or maximum
     * \param description the constraint description (note when \c text is empty)
     */
    void bound(const std::optional<std::string>& text, bool exclusive, bool minimum, std::string description);
    // Methods -
  };

  /*!
   * \brief Kind of a value
   * \since 0.4
   */
  enum class ValueKind {
    /*! Scalar: simple type */
    SCALAR,

    /*! Described object: complex type */
    OBJECT,

    /*! Map: \c entry elements with \c key and \c value elements */
    MAP
  };

  /*!
   * \brief Description of a value: scalar, object or map
   * \since 0.4
   */
  struct ValueDescription {
    /*! Kind of the value */
    anch::xsd::ValueKind kind = anch::xsd::ValueKind::SCALAR;

    /*! Value can be \c xsi:nil ( \c std::optional and pointers) */
    bool nillable = false;

    /*! Scalar type ( \c SCALAR ) */
    anch::xsd::SimpleDescription simple;

    /*! Key of the object description in \ref Descriptions::objects ( \c OBJECT ) */
    std::string object;

    /*! Minimum number of entries ( \c MAP ) */
    std::size_t minEntries = 0;

    /*! Maximum number of entries, unbounded when absent ( \c MAP ) */
    std::optional<std::size_t> maxEntries;

    /*! Value of the entries ( \c MAP ) */
    std::shared_ptr<anch::xsd::ValueDescription> entries;

    /*! Constraints of objects and maps which are not expressed by the schema (scalars have their own) */
    std::vector<std::string> notes;
  };

  /*!
   * \brief Kind of a field
   * \since 0.4
   */
  enum class FieldKind {
    /*! Element (or repeated elements) */
    ELEMENT,

    /*! Attribute (scalar) */
    ATTRIBUTE,

    /*! Text (scalar): the type has a simple content */
    TEXT
  };

  /*!
   * \brief Description of a field of an object
   * \since 0.4
   */
  struct FieldDescription {
    /*! XML name (element or attribute) */
    std::string name;

    /*! Kind of the field */
    anch::xsd::FieldKind kind = anch::xsd::FieldKind::ELEMENT;

    /*! Namespace, the one of the element of the object when absent (elements) or no namespace (attributes) */
    std::optional<std::string> ns;

    /*! Field present in every document (required field which is read and written) */
    bool required = false;

    /*! Collection: repeated elements, or items in a wrapper */
    bool collection = false;

    /*! Wrapper element of the items of a collection, repeated elements when it is empty */
    std::string wrapper;

    /*! Minimum number of items of a collection */
    std::size_t minItems = 0;

    /*! Maximum number of items of a collection, unbounded when absent */
    std::optional<std::size_t> maxItems;

    /*! Constraints of a collection which are not expressed by the schema */
    std::vector<std::string> notes;

    /*! Value, or value of the items of a collection */
    anch::xsd::ValueDescription value;
  };

  /*!
   * \brief Element of an object which is a root element (and a named type in its namespace)
   * \since 0.4
   */
  struct ElementDescription {
    /*! Element name */
    std::string name;

    /*! Element namespace (empty: no namespace) */
    std::string ns;
  };

  /*!
   * \brief Description of an object: its element and its fields, in the order of the documents
   * \since 0.4
   */
  struct ObjectDescription {
    /*! Root element ( \c anch::xml::Element ) */
    std::optional<anch::xsd::ElementDescription> element;

    /*! Fields */
    std::vector<anch::xsd::FieldDescription> fields;
  };

  /*!
   * \brief Description of the documents: objects and root objects
   *
   * Descriptions are built from \c anch::Mapping by \ref describe , or by other generators (anch-oas-gen) ; they
   * are turned into schemas by \ref generate .
   *
   * \since 0.4
   */
  struct Descriptions {
    /*! Objects by key (objects reference others by their key: they can be recursive) */
    std::map<std::string, anch::xsd::ObjectDescription> objects;

    /*! Keys of the root objects (in this order) */
    std::vector<std::string> roots;
  };

  /*!
   * Describe types described by \c anch::Mapping and the types they use (objects keys are the C++ types names)
   * \tparam T the first root type
   * \tparam U the other root types
   * \return the descriptions
   */
  template<anch::xml::Mapped T, anch::xml::Mapped... U>
  anch::xsd::Descriptions describe();

}  // anch::xsd

#include "xsd/impl/description.hpp"

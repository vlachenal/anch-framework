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

#include <istream>
#include <memory>
#include <string_view>

#include "xml/mappingOptions.hpp"
#include "xml/xsd/schema.hpp"

namespace anch::xml::xsd::detail {

  struct Compiled;

}  // anch::xml::xsd::detail

namespace anch::xml::xsd {

  /*!
   * \brief Validator of documents against XML schemas
   *
   * The schemas are compiled once (types resolved, patterns compiled); documents are validated in a stream (with the
   * limits of the reader context) and the first error is raised with its position and the XPath of the value in error,
   * as the objects mapping ( \c anch::xml::MappingError ).\n
   * Validated: root element declared by a global element, sequences (order, \c minOccurs , \c maxOccurs ), attributes
   * ( \c use , \c fixed ), \c xsi:nil , empty and simple contents, lexical forms of the built-in types (XML Schema 1.1:
   * \c +INF is a float), facets (lengths, patterns, enumerations, numeric bounds, digits), \c default and \c fixed
   * values. Not validated: identity constraints ( \c ID uniqueness, \c IDREF targets), prefixes of \c xs:QName values.
   * \c xsi:type is refused ; attributes of the \c xml namespace ( \c xml:lang , ...) are accepted, as by the objects
   * mapping.
   *
   * \author Vincent Lachenal
   *
   * \since 0.4
   */
  class ANCH_XML_EXPORT Validator {

    // Attributes +
  private:
    /*! Compiled schemas */
    std::shared_ptr<const anch::xml::xsd::detail::Compiled> _compiled;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Validator constructor
     *
     * \param schemas the schemas
     *
     * \throw anch::xml::xsd::SchemaError unresolved reference, invalid facet, unsupported built-in type or facet
     */
    explicit Validator(const anch::xml::xsd::SchemaSet& schemas);
    // Constructors -

    // Methods +
  public:
    /*!
     * Validate a document
     *
     * \param input the input stream
     * \param options the options (limits)
     *
     * \throw anch::xml::MappingError invalid document: \c UNEXPECTED_FIELD (undeclared element or attribute, element
     *        out of order, too many occurrences), \c MISSING_FIELD , \c INVALID_FORMAT (invalid XML or lexical form),
     *        \c CONSTRAINT_VIOLATION (facet), limits
     */
    void validate(std::istream& input,
		  const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS) const;

    /*!
     * Validate a document
     *
     * \param document the document
     * \param options the options (limits)
     *
     * \throw anch::xml::MappingError invalid document
     */
    void validate(std::string_view document,
		  const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS) const;
    // Methods -

  };

}  // anch::xml::xsd

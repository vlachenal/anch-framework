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

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "xml/xml.hpp"
#include "xsd/description.hpp"
#include "xsd/schema.hpp"

namespace anch::xsd {

  /*!
   * \brief Options of the schemas generation
   *
   * \since 0.4
   */
  struct GenerationOptions {
    /*! Location (file name) of the schema of a namespace, used by \c xs:import ( \ref defaultLocation by default) */
    std::function<std::string(std::string_view uri)> location;
  };

  /*!
   * Default location of the schema of a namespace: \c schema.xsd without namespace, the namespace with \c _ instead
   * of the characters which are neither letters, digits, \c . nor \c - , and \c .xsd otherwise
   * ( \c urn:example:pets gives \c urn_example_pets.xsd )
   *
   * \param uri the namespace
   *
   * \return the location
   */
  ANCH_XSD_EXPORT std::string defaultLocation(std::string_view uri);

  /*!
   * \brief Generated schemas, and the constraints they do not express
   *
   * \since 0.4
   */
  struct Generated {
    /*! Schemas by target namespace */
    anch::xsd::SchemaSet schemas;

    /*! Constraints which are not expressed by facets (ECMAScript patterns, custom constraints, ...), with their path:
     *  they are written as \c xs:annotation and checked by the objects mapping */
    std::vector<std::string> warnings;
  };

  /*!
   * Generate the schemas of the documents of types described by \c anch::Mapping (one schema by namespace): global
   * elements of the root types, their complex types (named by \ref anch::xml::Element "Element" in its namespace,
   * anonymous elsewhere), and the facets of the constraints.\n
   * Documents written by \c anch::xml::serialize are valid for these schemas, and documents read by
   * \c anch::xml::deserialize are valid unless a constraint is not expressed by facets (see
   * \ref Generated::warnings ).
   *
   * \tparam T the first root type
   * \tparam U the other root types
   *
   * \param options the options
   *
   * \return the schemas and the warnings
   *
   * \throw std::logic_error recursive type without \ref anch::xml::Element in the namespace where it is used, or
   *        global components of a namespace declared twice differently
   */
  template<anch::xml::Mapped T, anch::xml::Mapped... U>
  anch::xsd::Generated generate(const anch::xsd::GenerationOptions& options = {});

  /*!
   * Generate the schemas of described documents (one schema by namespace): global elements of the root objects,
   * their complex types (named by their element in its namespace, anonymous elsewhere), and the facets of the
   * constraints. \c generate<T...>() is <tt>generate(describe<T...>())</tt>.
   * \param descriptions the descriptions (see \ref describe )
   * \param options the options
   * \return the schemas and the warnings
   * \throw std::logic_error root object without element, unknown object key, recursive object without element in
   *        the namespace where it is used, text with elements, or global components of a namespace declared twice
   *        differently
   */
  ANCH_XSD_EXPORT anch::xsd::Generated generate(const anch::xsd::Descriptions& descriptions,
						const anch::xsd::GenerationOptions& options = {});

}  // anch::xsd

#include "xsd/impl/generator.hpp"

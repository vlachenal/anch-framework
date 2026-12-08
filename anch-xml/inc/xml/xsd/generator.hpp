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

#include <functional>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <typeindex>
#include <utility>
#include <vector>

#include "xml/xml.hpp"
#include "xml/xsd/schema.hpp"

namespace anch::xml::xsd {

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
  ANCH_XML_EXPORT std::string defaultLocation(std::string_view uri);

  /*!
   * \brief Generated schemas, and the constraints they do not express
   *
   * \since 0.4
   */
  struct Generated {
    /*! Schemas by target namespace */
    anch::xml::xsd::SchemaSet schemas;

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
  anch::xml::xsd::Generated generate(const anch::xml::xsd::GenerationOptions& options = {});

}  // anch::xml::xsd

namespace anch::xml::xsd::detail {

  /*! Kind of a built-in type: the facets it accepts */
  enum class Kind {
    STRING,
    BOOLEAN,
    DECIMAL,
    FLOAT,
    DATE
  };

  /*! Simple type being built: built-in base and facets */
  struct SimpleBuilder {
    /*! Built-in base type */
    std::string builtin;

    /*! Base kind */
    anch::xml::xsd::detail::Kind kind = anch::xml::xsd::detail::Kind::STRING;

    /*! Facets (first pattern only) */
    anch::xml::xsd::Facets facets;

    /*! Other patterns (each one restricts the type again) */
    std::vector<std::string> patterns;

    /*! Constraints which are not facets */
    std::vector<std::string> notes;

    /*!
     * Add a pattern
     *
     * \param pattern the XSD pattern
     */
    ANCH_XML_EXPORT void pattern(const std::string& pattern);

    /*!
     * Build the type
     *
     * \return a built-in type or an anonymous restriction
     */
    ANCH_XML_EXPORT anch::xml::xsd::TypeRef build() const;
  };

  /*!
   * \brief Schemas generator state (non template part)
   *
   * \since 0.4
   */
  class ANCH_XML_EXPORT GeneratorState {

    // Attributes +
  protected:
    /*! Generated schemas and warnings */
    anch::xml::xsd::Generated _generated;

    /*! Named complex types generated (or being generated): namespace, name -> C++ type */
    std::map<std::pair<std::string, std::string>, std::type_index> _named;

    /*! Anonymous complex types being generated: namespace, C++ type */
    std::set<std::pair<std::string, std::type_index>> _building;
    // Attributes -

    // Methods +
  public:
    /*!
     * Generated schemas getter
     *
     * \return the schemas
     */
    anch::xml::xsd::Generated& generated() noexcept;

    /*!
     * Import a schema in another one
     *
     * \param from the importing schema namespace
     * \param uri the imported namespace
     */
    void addImport(const std::string& from, const std::string& uri);

    /*!
     * Declare a global element (once)
     *
     * \param uri the namespace
     * \param element the declaration
     *
     * \throw std::logic_error element declared differently
     */
    void addElement(const std::string& uri, const anch::xml::xsd::Element& element);

    /*!
     * Declare a global attribute (once)
     *
     * \param uri the namespace
     * \param attribute the declaration
     *
     * \throw std::logic_error attribute declared differently
     */
    void addAttribute(const std::string& uri, const anch::xml::xsd::Attribute& attribute);

    /*!
     * Name a simple type (simple content base): built-in types are kept, anonymous types are declared in the schema
     *
     * \param type the type
     * \param uri the schema namespace
     * \param name the wanted name
     *
     * \return the type name
     */
    anch::xml::xsd::QName nameSimpleType(const anch::xml::xsd::TypeRef& type, const std::string& uri,
					 const std::string& name);

    /*!
     * Add a warning
     *
     * \param path the path
     * \param notes the constraints which are not facets
     *
     * \return the documentation of the notes
     */
    std::string warn(const std::string& path, const std::vector<std::string>& notes);

    /*!
     * Set the schemas locations and their imports ones
     *
     * \param options the options
     */
    void locate(const anch::xml::xsd::GenerationOptions& options);
    // Methods -

  };

  /*!
   * \brief Schemas generator
   *
   * \since 0.4
   */
  class Generator: public anch::xml::xsd::detail::GeneratorState {

    // Methods +
  public:
    /*!
     * Generate the global element of a root type
     *
     * \tparam T the root type
     */
    template<anch::xml::Mapped T>
    void root();

    /*!
     * Type of a value
     *
     * \tparam V the value type
     * \tparam C the constraints types
     *
     * \param uri the element namespace
     * \param schemaUri the namespace of the schema where the type is defined
     * \param path the path (warnings and names)
     * \param collapse \ref anch::xml::collapse option
     * \param notes the constraints which are not expressed
     * \param constraints the constraints
     *
     * \return the type
     */
    template<typename V, typename... C>
    anch::xml::xsd::TypeRef typeOf(const std::string& uri, const std::string& schemaUri, const std::string& path,
				   bool collapse, std::vector<std::string>& notes, const C&... constraints);

    /*!
     * Complex type of a described type
     *
     * \tparam V the type
     *
     * \param uri the element namespace
     * \param schemaUri the namespace of the schema where the element is declared
     * \param path the path
     *
     * \return the type
     */
    template<typename V>
    anch::xml::xsd::TypeRef complexTypeOf(const std::string& uri, const std::string& schemaUri,
					  const std::string& path);

    /*!
     * Simple type of a scalar value
     *
     * \tparam V the value type
     * \tparam C the constraints types
     *
     * \param collapse \ref anch::xml::collapse option
     * \param notes the constraints which are not expressed
     * \param constraints the constraints
     *
     * \return the type
     */
    template<typename V, typename... C>
    anch::xml::xsd::TypeRef simpleTypeOf(bool collapse, std::vector<std::string>& notes, const C&... constraints);
    // Methods -

  };

  /*!
   * \brief Object mapper which generates the complex type of a described type
   *
   * \tparam T the described type
   *
   * \since 0.4
   */
  template<typename T>
  class TypeMapper {

    // Attributes +
  private:
    /*! Generator */
    anch::xml::xsd::detail::Generator& _generator;

    /*! Complex type */
    anch::xml::xsd::ComplexType& _type;

    /*! Namespace of the elements of the type */
    std::string _uri;

    /*! Namespace of the schema where the type is defined */
    std::string _schemaUri;

    /*! Path of the type */
    std::string _path;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref TypeMapper constructor
     *
     * \param generator the generator
     * \param type the complex type to fill
     * \param uri the namespace of the elements of the type
     * \param schemaUri the namespace of the schema where the type is defined
     * \param path the path of the type
     */
    TypeMapper(anch::xml::xsd::detail::Generator& generator, anch::xml::xsd::ComplexType& type, std::string uri,
	       std::string schemaUri, std::string path);
    // Constructors -

    // Methods +
  public:
    /*!
     * Register a member field
     *
     * \param name the field name
     * \param member the member
     * \param constraints the constraints and options
     *
     * \return \c this
     */
    template<typename P, typename... C>
    requires (anch::val::FieldConstraint<C, P> && ...)
    TypeMapper& registerField(const std::string& name, P T::* member, C&&... constraints);

    /*!
     * Register a field written only
     *
     * \param name the field name
     * \param getter the getter
     * \param constraints the constraints and options
     *
     * \return \c this
     */
    template<typename P, typename... C>
    requires (anch::val::FieldConstraint<C, P> && ...)
    TypeMapper& registerField(const std::string& name, std::function<P(const T&)> getter, C&&... constraints);

    /*!
     * Register a field read only
     *
     * \param name the field name
     * \param setter the setter
     * \param constraints the constraints and options
     *
     * \return \c this
     */
    template<typename P, typename... C>
    requires (anch::val::FieldConstraint<C, P> && ...)
    TypeMapper& registerField(const std::string& name, std::function<void(T&, const P&)> setter,
			      C&&... constraints);

    /*!
     * Register a field with a getter and a setter
     *
     * \param name the field name
     * \param getter the getter
     * \param setter the setter
     * \param constraints the constraints and options
     *
     * \return \c this
     */
    template<typename P, typename... C>
    requires (anch::val::FieldConstraint<C, P> && ...)
    TypeMapper& registerField(const std::string& name, std::function<P(const T&)> getter,
			      std::function<void(T&, const P&)> setter, C&&... constraints);

  private:
    /*!
     * Add a field to the type
     *
     * \param name the field name
     * \param both the field is read and written
     * \param constraints the constraints and options
     */
    template<typename P, typename... C>
    void add(const std::string& name, bool both, const C&... constraints);

    /*!
     * Add an element to the sequence: local element in the schema namespace or without namespace, reference to a
     * global element otherwise
     *
     * \param element the declaration (name, occurrences, type)
     * \param uri the element namespace
     */
    void place(anch::xml::xsd::Element element, const std::string& uri);
    // Methods -

  };

}  // anch::xml::xsd::detail

#include "xml/xsd/impl/generator.hpp"

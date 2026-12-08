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

#include <compare>
#include <cstddef>
#include <functional>
#include <istream>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "xml/mappingOptions.hpp"

namespace anch::xml::xsd {

  /*! XML Schema namespace */
  inline constexpr std::string_view XS_URI = "http://www.w3.org/2001/XMLSchema";

  /*!
   * \brief Qualified name of a schema component: namespace and local name
   *
   * \since 0.4
   */
  struct QName {
    /*! Namespace (empty without namespace) */
    std::string uri;

    /*! Local name */
    std::string local;

    /*!
     * Check if the name is set
     *
     * \return \c true when the local name is not empty
     */
    bool
    empty() const noexcept {
      return local.empty();
    }

    /*! Compare names */
    auto operator<=>(const QName&) const = default;
  };

  /*!
   * \brief White space processing of simple values ( \c whiteSpace facet)
   *
   * \since 0.4
   */
  enum class WhiteSpace {
    /*! Value is kept */
    PRESERVE,

    /*! Tabulations, line feeds and carriage returns are replaced by spaces */
    REPLACE,

    /*! White spaces are replaced, leading and trailing ones removed, sequences collapsed in one space */
    COLLAPSE
  };

  /*!
   * \brief Facets of a simple type restriction
   *
   * \since 0.4
   */
  struct Facets {
    /*! Exact length (characters, list items or octets) */
    std::optional<std::size_t> length;

    /*! Minimum length */
    std::optional<std::size_t> minLength;

    /*! Maximum length */
    std::optional<std::size_t> maxLength;

    /*! Patterns (XML Schema regular expressions): the value matches one of them */
    std::vector<std::string> patterns;

    /*! Enumeration (lexical forms) */
    std::vector<std::string> enumeration;

    /*! Minimum (inclusive) */
    std::optional<std::string> minInclusive;

    /*! Maximum (inclusive) */
    std::optional<std::string> maxInclusive;

    /*! Minimum (exclusive) */
    std::optional<std::string> minExclusive;

    /*! Maximum (exclusive) */
    std::optional<std::string> maxExclusive;

    /*! Maximum number of digits */
    std::optional<std::size_t> totalDigits;

    /*! Maximum number of fraction digits */
    std::optional<std::size_t> fractionDigits;

    /*! White space processing */
    std::optional<anch::xml::xsd::WhiteSpace> whiteSpace;

    /*!
     * Check if no facet is set
     *
     * \return \c true when no facet is set
     */
    ANCH_XML_EXPORT bool empty() const noexcept;

    /*! Compare facets */
    bool operator==(const Facets&) const = default;
  };

  struct SimpleType;
  struct ComplexType;

  /*!
   * \brief Type of an element or an attribute: a named type, or an anonymous definition
   *
   * \since 0.4
   */
  struct ANCH_XML_EXPORT TypeRef {
    /*! Named type (built-in types are in \ref XS_URI ) */
    anch::xml::xsd::QName name;

    /*! Anonymous simple type */
    std::shared_ptr<anch::xml::xsd::SimpleType> simple;

    /*! Anonymous complex type */
    std::shared_ptr<anch::xml::xsd::ComplexType> complex;

    /*!
     * Check if the type is set
     *
     * \return \c true when there is neither name nor definition
     */
    bool empty() const noexcept;

    /*! Compare types (anonymous definitions are compared by value) */
    bool operator==(const TypeRef& other) const;
  };

  /*!
   * \brief Simple type: restriction of a base type with facets, or list of an item type
   *
   * \since 0.4
   */
  struct SimpleType {
    /*! Name (empty for an anonymous type) */
    std::string name;

    /*! Restriction base type, or item type of a list */
    anch::xml::xsd::TypeRef base;

    /*! List of \ref base items (separated by white spaces) */
    bool list = false;

    /*! Facets (of the list for a list type) */
    anch::xml::xsd::Facets facets;

    /*! Documentation */
    std::string documentation;

    /*! Compare types */
    bool operator==(const SimpleType&) const = default;
  };

  /*!
   * \brief Attribute declaration (or reference)
   *
   * \since 0.4
   */
  struct Attribute {
    /*! Local name (empty for a reference) */
    std::string name;

    /*! Referenced global attribute */
    anch::xml::xsd::QName ref;

    /*! The attribute is in the target namespace (always for a global attribute) */
    bool qualified = false;

    /*! Type ( \c xs:anySimpleType when empty) */
    anch::xml::xsd::TypeRef type;

    /*! \c use="required" */
    bool required = false;

    /*! Default value */
    std::optional<std::string> defaultValue;

    /*! Fixed value */
    std::optional<std::string> fixed;

    /*! Documentation */
    std::string documentation;

    /*! Compare declarations */
    bool operator==(const Attribute&) const = default;
  };

  /*!
   * \brief Element declaration (or reference) and its occurrences
   *
   * \since 0.4
   */
  struct Element {
    /*! Local name (empty for a reference) */
    std::string name;

    /*! Referenced global element */
    anch::xml::xsd::QName ref;

    /*! The element is in the target namespace (always for a global element) */
    bool qualified = true;

    /*! Type ( \c xs:anyType when empty) */
    anch::xml::xsd::TypeRef type;

    /*! Minimum occurrences (in a sequence) */
    std::size_t minOccurs = 1;

    /*! Maximum occurrences (in a sequence), \c std::nullopt for \c unbounded */
    std::optional<std::size_t> maxOccurs = 1;

    /*! \c xsi:nil is allowed */
    bool nillable = false;

    /*! Default value */
    std::optional<std::string> defaultValue;

    /*! Fixed value */
    std::optional<std::string> fixed;

    /*! Documentation */
    std::string documentation;

    /*! Compare declarations */
    bool operator==(const Element&) const = default;
  };

  /*!
   * \brief Complex type: attributes, and a sequence of elements or a simple content
   *
   * \since 0.4
   */
  struct ComplexType {
    /*! Name (empty for an anonymous type) */
    std::string name;

    /*! Extension base: complex type of a complex content, simple type of a simple content (empty without
     *  derivation) */
    anch::xml::xsd::QName base;

    /*! Simple content: text of the \ref base type, and attributes */
    bool simpleContent = false;

    /*! Sequence of elements (complex content) */
    std::vector<anch::xml::xsd::Element> sequence;

    /*! Attributes */
    std::vector<anch::xml::xsd::Attribute> attributes;

    /*! Documentation */
    std::string documentation;

    /*! Compare types */
    bool operator==(const ComplexType&) const = default;
  };

  /*!
   * \brief Imported schema
   *
   * \since 0.4
   */
  struct Import {
    /*! Namespace */
    std::string uri;

    /*! Location */
    std::string location;

    /*! Compare imports */
    bool operator==(const Import&) const = default;
  };

  /*!
   * \brief Schema document: components of a target namespace
   *
   * \since 0.4
   */
  struct Schema {
    /*! Target namespace (empty without namespace) */
    std::string targetNamespace;

    /*! Location of the schema document (file name) */
    std::string location;

    /*! Imported schemas */
    std::vector<anch::xml::xsd::Import> imports;

    /*! Global elements */
    std::vector<anch::xml::xsd::Element> elements;

    /*! Global attributes */
    std::vector<anch::xml::xsd::Attribute> attributes;

    /*! Named complex types */
    std::vector<anch::xml::xsd::ComplexType> complexTypes;

    /*! Named simple types */
    std::vector<anch::xml::xsd::SimpleType> simpleTypes;

    /*! Documentation */
    std::string documentation;

    /*! Compare schemas */
    bool operator==(const Schema&) const = default;
  };

  /*!
   * \brief Schemas by target namespace, with the lookup of their global components
   *
   * \since 0.4
   */
  class ANCH_XML_EXPORT SchemaSet {

    // Attributes +
  private:
    /*! Schemas by target namespace */
    std::map<std::string, anch::xml::xsd::Schema, std::less<>> _schemas;
    // Attributes -

    // Methods +
  public:
    /*!
     * Get or create the schema of a namespace
     *
     * \param uri the target namespace
     *
     * \return the schema
     */
    anch::xml::xsd::Schema& schema(std::string_view uri);

    /*!
     * Get the schema of a namespace
     *
     * \param uri the target namespace
     *
     * \return the schema, \c nullptr when there is none
     */
    const anch::xml::xsd::Schema* find(std::string_view uri) const noexcept;

    /*!
     * Schemas getter
     *
     * \return the schemas by target namespace
     */
    const std::map<std::string, anch::xml::xsd::Schema, std::less<>>& schemas() const noexcept;

    /*!
     * Find a global element
     *
     * \param name the element name
     *
     * \return the declaration, \c nullptr when there is none
     */
    const anch::xml::xsd::Element* element(const anch::xml::xsd::QName& name) const noexcept;

    /*!
     * Find a global attribute
     *
     * \param name the attribute name
     *
     * \return the declaration, \c nullptr when there is none
     */
    const anch::xml::xsd::Attribute* attribute(const anch::xml::xsd::QName& name) const noexcept;

    /*!
     * Find a named complex type
     *
     * \param name the type name
     *
     * \return the type, \c nullptr when there is none
     */
    const anch::xml::xsd::ComplexType* complexType(const anch::xml::xsd::QName& name) const noexcept;

    /*!
     * Find a named simple type
     *
     * \param name the type name
     *
     * \return the type, \c nullptr when there is none
     */
    const anch::xml::xsd::SimpleType* simpleType(const anch::xml::xsd::QName& name) const noexcept;

    /*! Compare sets */
    bool operator==(const SchemaSet&) const = default;
    // Methods -

  };

  /*!
   * \brief Invalid or unsupported schema
   *
   * \since 0.4
   */
  class ANCH_XML_EXPORT SchemaError: public std::runtime_error {

    // Attributes +
  private:
    /*! Path of the component in error */
    std::string _path;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref SchemaError constructor
     *
     * \param path the path of the component in error (XPath in the schema document, or schema location)
     * \param message the message
     */
    SchemaError(const std::string& path, const std::string& message);
    // Constructors -

    // Accessors +
  public:
    /*!
     * Path getter
     *
     * \return the path of the component in error
     */
    const std::string& getPath() const noexcept;
    // Accessors -

  };

  /*!
   * \brief Schema document found by a \ref Resolver
   *
   * \since 0.4
   */
  struct Source {
    /*! Resolved location (identifies the document: a document is read once) */
    std::string location;

    /*! Document content */
    std::unique_ptr<std::istream> input;
  };

  /*!
   * \brief Resolver of the documents of \c xs:include and \c xs:import : location ( \c schemaLocation ) and location
   * of the document which refers to it -> document, with a \c nullptr input when it is not found
   *
   * \since 0.4
   */
  using Resolver = std::function<anch::xml::xsd::Source(std::string_view location, std::string_view base)>;

  /*!
   * Resolver of local files: locations are relative to the directory of the document which refers to them, URL (with
   * \c :// ) are refused
   *
   * \return the resolver
   */
  ANCH_XML_EXPORT anch::xml::xsd::Resolver fileResolver();

  /*!
   * Read a schema document, and the documents it includes and imports (with their \c schemaLocation and a resolver).
   * The supported subset is: \c xs:schema , \c xs:element , \c xs:attribute , \c xs:complexType ( \c xs:sequence ,
   * \c xs:simpleContent and \c xs:complexContent extensions), \c xs:simpleType (restriction with facets,
   * \c xs:list ), \c xs:annotation , \c xs:include and \c xs:import ; other constructs ( \c xs:choice , \c xs:all ,
   * \c xs:any , \c xs:group , \c xs:union , substitution groups, ...) are refused.
   *
   * \param input the schema document
   * \param location the location of the document (errors, relative locations)
   * \param resolver the resolver of the included and imported documents (without resolver, \c xs:include is
   *        refused and \c xs:import does not read documents)
   * \param options the options (limits of the documents)
   *
   * \return the schemas by target namespace
   *
   * \throw anch::xml::xsd::SchemaError invalid or unsupported schema
   * \throw anch::xml::MappingError invalid XML document or limit
   */
  ANCH_XML_EXPORT anch::xml::xsd::SchemaSet parse(std::istream& input, std::string_view location = {},
						  const anch::xml::xsd::Resolver& resolver = {},
						  const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Read a schema file, and the local files it includes and imports ( \ref fileResolver )
   *
   * \param path the file path
   * \param options the options (limits of the documents)
   *
   * \return the schemas by target namespace
   *
   * \throw anch::xml::xsd::SchemaError invalid or unsupported schema, file not found
   * \throw anch::xml::MappingError invalid XML document or limit
   */
  ANCH_XML_EXPORT anch::xml::xsd::SchemaSet load(const std::string& path,
						 const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Write a schema document
   *
   * \param schema the schema
   * \param out the output stream
   * \param options the options (indentation, declaration)
   */
  ANCH_XML_EXPORT void write(const anch::xml::xsd::Schema& schema, std::ostream& out,
			     const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Write a schema document
   *
   * \param schema the schema
   * \param options the options (indentation, declaration)
   *
   * \return the document
   */
  ANCH_XML_EXPORT std::string write(const anch::xml::xsd::Schema& schema,
				    const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

}  // anch::xml::xsd

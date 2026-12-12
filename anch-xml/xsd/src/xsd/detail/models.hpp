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

// Internal header: models generator from XML schemas (not installed)

#include <map>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "codegen/naming.hpp"
#include "codegen/text.hpp"
#include "xsd/modelGenerator.hpp"
#include "xsd/schema.hpp"

namespace anch::xsd::detail::models {

  // C++ names, literals and comments (anch-codegen) +
  using anch::codegen::commentSafe;
  using anch::codegen::DocLines;
  using anch::codegen::enumValueName;
  using anch::codegen::isDigit;
  using anch::codegen::isKeyword;
  using anch::codegen::isMacro;
  using anch::codegen::join;
  using anch::codegen::literal;
  using anch::codegen::memberName;
  using anch::codegen::pascal;
  using anch::codegen::trim;
  using anch::codegen::writeDoc;
  // C++ names, literals and comments (anch-codegen) -

  // Model +
  /*! Scalar category */
  enum class Category {
    STRING,  // strings: lengths, patterns, enumerations
    TEXT,    // other strings (durations, binaries, ...): no length nor pattern
    BOOLEAN,
    INTEGER,
    FLOAT,
    DATE,    // anch::date types
    UUID
  };

  /*! Scalar type */
  struct Scalar {
    std::string cpp;
    Category category = Category::STRING;
    bool collapse = false;
    std::string enumeration; // name of the enum class
    std::vector<std::string> constraints;
    std::vector<std::string> lost; // what is not generated exactly (warnings)
  };

  /*! Field shape */
  enum class Shape {
    VALUE,
    OPTIONAL,
    POINTER,
    VECTOR,
    MAP
  };

  /*! Field kind */
  enum class Kind {
    ELEMENT,
    ATTRIBUTE,
    TEXT
  };

  /*! Field */
  struct Field {
    std::string xml;
    std::string member;
    std::string description;
    Kind kind = Kind::ELEMENT;
    std::string uri;
    std::string cpp;
    std::string model; // generated structure of the value
    Shape shape = Shape::VALUE;
    bool itemOptional = false;
    bool required = false;
    bool collapse = false;
    std::string wrapper;
    std::vector<std::string> constraints;
    std::vector<std::string> itemConstraints;
    std::string initializer;
    std::optional<Scalar> scalar; // scalar value type
  };

  /*! Structure */
  struct Model {
    std::string name;
    std::string description;
    std::string target; // namespace of its qualified elements
    std::vector<Field> fields;
    std::vector<std::string> skipped;
    std::set<std::string> contexts; // namespaces of the elements of this type
    std::optional<std::pair<std::string, std::string>> element; // root element: name and namespace
    bool building = false;
  };

  /*! Enumeration */
  struct Enumeration {
    std::string name;
    std::string description;
    std::vector<std::pair<std::string, std::string>> values; // value, identifier
  };

  /*! Unsupported construct: field not generated */
  struct Unsupported {
    std::string reason;
  };

  /*! Built-in type */
  struct Builtin {
    std::string_view name;
    std::string_view cpp;
    Category category;
    bool collapse;
    std::string_view min = {};
    std::string_view max = {};
  };
  // Model -

  /*!
   * \brief Models generator: models and their anch-xml descriptions from XML schemas
   */
  class Generator {

    // Attributes +
  private:
    const SchemaSet& _schemas;
    const anch::xsd::ModelOptions& _options;
    std::vector<std::string> _warnings;
    std::map<std::string, Model> _models;
    std::vector<std::string> _modelOrder; // creation order
    std::vector<Enumeration> _enums;
    std::set<std::string> _names; // types names
    std::map<QName, std::string> _namedModels;
    std::map<QName, std::string> _globalModels;
    std::map<QName, std::string> _namedEnums;
    std::map<const anch::xsd::SimpleType*, std::string> _anonymousEnums;
    std::map<QName, std::string> _reserved; // names of the named complex types
    std::vector<QName> _simpleGlobals; // global elements of simple types
    std::set<QName> _references; // referenced global elements
    bool _date = false;
    bool _time = false;
    bool _offsetTime = false;
    bool _day = false;
    bool _uuid = false;
    // Attributes -

    // Constructors +
  public:
    /*!
     * Generator constructor
     *
     * \param schemas the schemas
     * \param options the options
     */
    Generator(const anch::xsd::SchemaSet& schemas, const anch::xsd::ModelOptions& options);
    // Constructors -

    // Methods +
  public:
    /*!
     * Generate the models
     *
     * \return the generated files and the warnings
     *
     * \throw anch::xsd::GeneratorError unsupported schema in strict mode
     */
    anch::xsd::GeneratedModels generate();

  private:
    // Models (modelGenerator.cpp) +
    /*! Warning: what is not generated exactly (error in strict mode) */
    void unsupportedWarning(const std::string& path, const std::string& reason);

    /*! Warning (also in strict mode) */
    void warn(const std::string& path, const std::string& reason);

    /*! Reserve a type name which is not used yet, nor a keyword or a macro ( \c base , \c base2 , ...) */
    std::string uniqueName(const std::string& base);

    /*! Structure of a global element */
    void global(const QName& name);

    /*! Structure of a named complex type */
    std::string named(const QName& name);

    /*!
     * Structure of a type when it is a complex type
     *
     * \param ref the type
     * \param uri the namespace of the schema where it is used
     * \param hint the name of an anonymous type
     * \param path the path
     * \param global the global element (its anonymous type is shared by its references)
     *
     * \return the structure name, \c std::nullopt for a simple type
     */
    std::optional<std::string> modelOf(const TypeRef& ref, const std::string& uri, const std::string& hint, const std::string& path,
				       const QName* global = nullptr);

    /*! Build the structure of a complex type: attributes, elements and text */
    void build(const std::string& name, const anch::xsd::ComplexType& type, const std::string& uri,
	       const std::string& path);

    /*! Scalar value of a field */
    void scalarField(Field& field, const Scalar& scalar, const std::string& path);

    /*! Field of an attribute (local or referenced) */
    Field attribute(const anch::xsd::Attribute& attribute, const std::string& uri, const std::string& owner,
		    const std::string& path);

    /*! Map: entry elements (minOccurs 0) with a key ( xs:string ) and a value, in the namespace of the map */
    const anch::xsd::Element* mapValue(const anch::xsd::Element& element, const std::string& uri, const std::string& elementUri);

    /*! Wrapped collection: one repeated element, in the namespace of the wrapper */
    const anch::xsd::Element* wrappedItem(const anch::xsd::Element& element, const std::string& uri, const std::string& elementUri);

    /*! Value of an element: structure or scalar */
    void value(Field& field, const anch::xsd::Element& declaration, const std::string& uri, const std::string& hint,
	       const std::string& path, const QName* global);

    /*! Field of an element of a sequence (local or referenced) */
    Field element(const anch::xsd::Element& particle, const std::string& uri, const std::string& owner,
		  const std::string& path);

    /*!
     * Structures order: members by value (and std::optional) are complete; a structure which contains itself by value
     * (cycle) gets a std::shared_ptr
     */
    std::vector<std::string> sort();
    // Models (modelGenerator.cpp) -

    // Simple types (simpleTypes.cpp) +
    /*! Simple type and its restrictions, from the most derived */
    struct Chain {
      std::vector<std::pair<QName, const anch::xsd::SimpleType*>> steps;
      const Builtin* builtin = nullptr;
      bool list = false;
    };

    /*! Restrictions chain of a simple type, to its built-in type */
    Chain chainOf(const TypeRef& ref);

    /*!
     * Resolve a simple type
     *
     * \param ref the type
     * \param hint the name of its enumeration when it is anonymous
     */
    Scalar resolveSimple(const TypeRef& ref, const std::string& hint);

    /*! Check if a step of the chain has only this pattern (UUID, dates, ...) */
    static bool hasPattern(const Chain& chain, const std::string& pattern);

    /*! Enumeration of a simple type (generated once): its name */
    std::string enumeration(const QName& name, const anch::xsd::SimpleType& type, const std::string& hint);

    /*! Constraints of the facets of a step (what is not generated exactly is in \c res.lost ) */
    void facets(Scalar& res, const anch::xsd::Facets& facets, const std::set<std::string>& known);

    /*! Initializer of a scalar member from a default value (std::nullopt when it can not be written) */
    std::optional<std::string> initializer(const Scalar& scalar, const std::string& value);
    // Simple types (simpleTypes.cpp) -

    // Writing (modelWriter.cpp) +
    /*! Write the banner of the generated files */
    void writeBanner(std::ostream& out) const;

    /*! C++ type of a member ( \c std::optional , \c std::shared_ptr , containers) */
    static std::string memberType(const Field& field);

    /*! Type qualified by the models namespace */
    std::string qualified(const std::string& type) const;

    /*! Write the models header: enumerations, structures and their descriptions */
    void writeHeader(std::ostream& out, const std::vector<std::string>& order) const;

    /*! Write the description of a structure ( \c anch::Mapping specialization) */
    void writeDescription(std::ostream& out, const Model& model) const;
    // Writing (modelWriter.cpp) -

    // Methods -

  };

}  // anch::xsd::detail::models

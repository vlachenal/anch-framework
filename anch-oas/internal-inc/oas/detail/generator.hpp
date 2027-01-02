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

// Internal header: models and endpoints generator (not installed)

#include <map>
#include <ostream>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "codegen/naming.hpp"
#include "codegen/text.hpp"
#include "oas/detail/helpers.hpp"
#include "oas/detail/model.hpp"
#include "oas/modelGenerator.hpp"
#include "oas/spec.hpp"

namespace anch::oas::detail {

  // C++ names, literals and comments (anch-codegen) +
  using anch::codegen::commentSafe;
  using anch::codegen::enumValueName;
  using anch::codegen::isAlnum;
  using anch::codegen::isDigit;
  using anch::codegen::isIdentifier;
  using anch::codegen::isLower;
  using anch::codegen::isUpper;
  using anch::codegen::join;
  using anch::codegen::literal;
  using anch::codegen::memberName;
  using anch::codegen::pascal;
  using anch::codegen::toUpper;
  using anch::codegen::writeDoc;
  // C++ names, literals and comments (anch-codegen) -

  /*!
   * \brief Models generator: models, XML schemas and endpoints of an OpenAPI document
   */
  class Generator {

    // Attributes +
  private:
    /*! OpenAPI document */
    const OpenAPI& _api;
    /*! Options */
    const ModelOptions& _options;
    /*! Used type names */
    std::set<std::string> _names;
    /*! Type name of each component schema */
    std::map<std::string,std::string> _componentTypes;
    /*! Models names */
    std::set<std::string> _modelNames;
    /*! Models to build: name and schema */
    std::vector<std::pair<std::string,const Schema*>> _pending;
    /*! Resolved properties types (inherited properties are resolved once) */
    std::map<const Schema*,Type> _resolved;
    /*! Unsupported properties: reason */
    std::map<const Schema*,std::string> _unsupported;
    /*! Properties constraints (inherited properties constraints are computed once) */
    std::map<const Schema*,Constraints> _constraints;
    /*! Built models */
    std::map<std::string,Model> _models;
    /*! Enumerations */
    std::map<std::string,Enumeration> _enums;
    /*! Component schemas resolved as alias */
    std::map<std::string,Type> _aliasTypes;
    /*! Component schemas which can not be resolved: reason */
    std::map<std::string,std::string> _aliasErrors;
    /*! Component schemas being resolved (recursive aliases detection) */
    std::set<std::string> _resolving;
    /*! Aliases */
    std::vector<Alias> _aliases;
    /*! Warnings */
    std::vector<std::string> _warnings;
    /*! Operations (endpoints) */
    std::vector<Op> _operations;
    /*! Operations methods names */
    std::set<std::string> _operationNames;
    /*! \c anch::UUID is used */
    bool _uuid = false;
    /*! \c anch::date::DateTime or \c anch::date::Date is used */
    bool _date = false;
    /*! Models used as form bodies: their form mapping */
    std::map<std::string,FormMapping> _forms;
    /*! \c anch::rest::Part is used in models */
    bool _parts = false;
    /*! Form codecs used by operations */
    std::set<std::string> _formCodecs;
    /*! \c anch::rest::Form is used as raw body */
    bool _rawForm = false;
    /*! XML representation of the models is generated */
    bool _xml = false;
    /*! Component name of each component model (default root element name) */
    std::map<std::string,std::string> _componentOfType;
    /*! XML codecs used by operations */
    std::set<std::string> _xmlCodecs;
    // Attributes -

    // Constructors +
  public:
    /*!
     * Generator constructor
     *
     * \param api the OpenAPI document
     * \param options the options
     */
    Generator(const OpenAPI& api, const ModelOptions& options);
    // Constructors -

    // Methods +
  public:
    /*!
     * Generate the models, their XML schemas and their endpoints
     *
     * \return the generated files and the warnings
     *
     * \throw GeneratorError invalid options or unsupported schema in strict mode
     */
    GeneratedModels generate();

  private:
    // Models (modelGenerator.cpp) +
    /*!
     * Check the options (file name, namespace, API name, XML)
     *
     * \throw GeneratorError invalid option
     */
    void checkOptions() const;

    /*!
     * Warning: the schema is not generated (error in strict mode)
     *
     * \param path the schema path
     * \param reason why the schema is not generated
     */
    void warn(const std::string& path, const std::string& reason);

    /*!
     * Constraint warning: the property is generated without this constraint (error in strict mode)
     */
    void constraintWarning(const std::string& path, const std::string& reason);

    /*!
     * Add a warning, once: the properties of a composed schema ( \c allOf ) are generated in several models
     *
     * \param warning the warning
     */
    void addWarning(std::string warning);

    /*!
     * Check if the document uses XML: \c xml objects in schemas, \c application/xml or \c text/xml bodies
     */
    bool usesXml() const;

    /*!
     * Reserve a type name which is not used yet ( \c base , \c base2 , ...)
     *
     * \param base the type name
     *
     * \return the reserved type name
     */
    std::string uniqueName(const std::string& base);

    /*!
     * Check if schema is a file ( \c string with \c binary format) or an array of files
     */
    static bool isBinary(const Schema& schema);

    /*!
     * Check if a schema is generated as a model: object or \c allOf composition
     *
     * \param schema the schema
     *
     * \return \c true for model
     */
    static bool isModel(const Schema& schema);

    /*!
     * Check if a schema is generated as an enumeration: string values (and \c null )
     *
     * \param schema the schema
     *
     * \return \c true for enumeration
     */
    static bool isStringEnum(const Schema& schema);

    /*!
     * Check if \c null is allowed: \c nullable or \c null value in \c enum
     *
     * \param schema the schema
     *
     * \return \c true when \c null is allowed
     */
    static bool hasNull(const Schema& schema);

    /*!
     * Add an enumeration (identifiers of its values are unique)
     *
     * \param name the type name
     * \param schema the schema
     */
    void addEnum(const std::string& name, const Schema& schema);

    /*!
     * Build a model: fields of the properties (after \c allOf merge), root element, form parts
     *
     * \param name the type name
     * \param schema the schema
     */
    void buildModel(const std::string& name, const Schema& schema);

    /*!
     * Sort models: strongly connected components (Tarjan) of the models graph, dependencies first.\n
     * Single value references inside a component (recursion) become \c std::shared_ptr .
     *
     * \return the models in declaration order
     */
    std::vector<std::string> sortModels();
    // Models (modelGenerator.cpp) -

    // Types resolution (schemaResolver.cpp) +
    /*!
     * Component schema from reference
     */
    std::string componentName(const std::string& ref) const;

    /*!
     * Resolve component schema which is neither a model nor an enumeration (once)
     */
    Type resolveComponent(const std::string& name);

    /*!
     * Resolve schema C++ type
     *
     * \param schema the schema
     * \param name the name to use for inline model or enumeration
     */
    Type resolve(const Schema& schema, const std::string& name);

    /*!
     * Merge \c allOf schemas: properties (with the model which declares them), required properties and additional
     * properties
     */
    void merge(const Schema& schema, const std::string& owner, Composite& result, std::set<const Schema*>& path);

    /*!
     * Resolve property type once: inherited properties share their types and warnings
     *
     * \throw Skipped unsupported property (the warning is reported once)
     */
    Type resolveProperty(const std::string& json, const Property& property);
    // Types resolution (schemaResolver.cpp) -

    // Constraints and XML options (constraintsGenerator.cpp) +
    /*!
     * Warn when a minimum size is greater than the maximum one: no value can be valid (error in strict mode)
     *
     * \param min the minimum
     * \param max the maximum
     * \param minKeyword the minimum keyword
     * \param maxKeyword the maximum keyword
     * \param path the property path
     */
    void inconsistent(const std::optional<uint64_t>& min, const std::optional<uint64_t>& max,
		      const std::string& minKeyword, const std::string& maxKeyword, const std::string& path);

    /*!
     * Schema which holds value constraints: references to alias components are followed
     *
     * \param schema the property (or items) schema
     *
     * \return the schema, \c nullptr for models and enumerations (they have no value constraint)
     */
    const Schema* constrained(const Schema& schema) const;

    /*!
     * Value constraints of single value: string, number and enumeration constraints
     *
     * \param schema the schema which holds constraints ( \c nullptr for none)
     * \param type the value type
     * \param path the property path for warnings
     * \param res the constraints to complete
     */
    void valueConstraints(const Schema* schema, const Type& type, const std::string& path, Constraints& res);

    /*!
     * Property constraints (computed once: inherited properties share their constraints and warnings)
     *
     * \param property the property schema
     * \param type the property type
     * \param path the property path for warnings
     *
     * \return the constraints
     */
    const Constraints& propertyConstraints(const Schema& property, const Type& type, const std::string& path);

    /*!
     * XML field options of a property: \c xml object of the property (and of its items for arrays)
     *
     * \param json the property name
     * \param property the property schema
     * \param field the field (type, XML options of the XML schemas are set)
     * \param path the property path for warnings
     *
     * \return the options (C++ expressions)
     */
    std::vector<std::string> xmlOptions(const std::string& json, const Schema& property, Field& field, const std::string& path);
    // Constraints and XML options (constraintsGenerator.cpp) -

    // Models writing (modelWriter.cpp) +
    /*!
     * Qualified C++ type: generated types are prefixed by the models namespace
     *
     * \param type the type
     *
     * \return the qualified type
     */
    std::string qualified(const Type& type) const;

    /*!
     * Member initializer: value types are initialized (\c anch::date::DateTime default is epoch)
     */
    static std::string initializer(const Field& field);

    /*!
     * C++ type of a field or an argument
     *
     * \param type the type
     * \param optional \c std::optional
     * \param pointer \c std::shared_ptr (recursive model)
     *
     * \return the C++ type
     */
    static std::string cppType(const Type& type, bool optional, bool pointer);

    /*!
     * Write the banner of the generated files
     *
     * \param out the output stream
     */
    void writeBanner(std::ostream& out) const;

    /*!
     * Write the models header: enumerations, aliases, models and their descriptions ( \c anch::Mapping ,
     * \c anch::ScalarMapping , \c anch::xml::Element )
     *
     * \param out the output stream
     * \param order the models in declaration order
     */
    void writeHeader(std::ostream& out, const std::vector<std::string>& order) const;

    /*!
     * Write the models source
     *
     * \param out the output stream
     */
    void writeSource(std::ostream& out) const;
    // Models writing (modelWriter.cpp) -

    // XML schemas (xsdGenerator.cpp) +
    /*!
     * Generate the XML schemas of the models (every model is a root element)
     *
     * \param order the models in declaration order
     * \param res the generated models to complete
     */
    void generateSchemas(const std::vector<std::string>& order, GeneratedModels& res);
    // XML schemas (xsdGenerator.cpp) -

    // Endpoints (endpointGenerator.cpp) +
    /*!
     * Collect operations of document paths: types are resolved (inline schemas become models)
     */
    void collectOperations();

    /*!
     * Build operation
     *
     * \param method the OpenAPI method ( \c get , \c post , ...)
     * \param path the path pattern
     * \param item the path item
     * \param operation the operation
     *
     * \return the operation
     *
     * \throw Unsupported unsupported operation
     */
    Op buildOperation(const std::string& method, const std::string& path, const anch::oas::PathItem& item,
		      const anch::oas::Operation& operation);

    /*!
     * Build operation security from its security requirements or from the document ones
     *
     * \param where the operation path in the document
     * \param operation the operation
     *
     * \return the security, empty when the document has no security
     *
     * \throw Unsupported unsupported security scheme (the operation is not generated: never without its security)
     * \throw GeneratorError unknown security scheme
     */
    std::optional<OpSecurity> buildSecurity(const std::string& where, const anch::oas::Operation& operation);

    /*!
     * API key security schemes and the names of their client filters
     *
     * \return the scheme names and filter method names
     */
    std::vector<std::pair<std::string, std::string>> apiKeyFilters() const;

    /*!
     * Security schemes documentation of the client class
     *
     * \return the documentation (empty without security scheme)
     */
    std::string clientSecurityDoc() const;

    /*!
     * Parameter from reference
     *
     * \param parameter the parameter or its reference
     *
     * \return the parameter
     *
     * \throw GeneratorError unknown reference
     */
    const anch::oas::Parameter& parameter(const anch::oas::Parameter& parameter) const;

    /*!
     * Check if a body is read and written by the XML codecs: object, collection or map of objects, when XML is
     * generated (other XML bodies are raw streams)
     *
     * \param schema the body schema
     *
     * \return \c true when the XML codecs are used
     */
    bool xmlBody(const Schema& schema) const;

    /*!
     * Add the XML codecs of a body: same schema as the other media types, model or collection of models
     *
     * \param codecs the codecs of the body ( \c consumes or \c produces )
     * \param xmls the XML media types of the body
     * \param schema the schema of the body
     * \param type the type of the body
     * \param where the operation path for warnings
     * \param what the body kind for warnings
     */
    void addXmlCodecs(std::vector<std::string>& codecs, const std::vector<BodyContent>& xmls,
		      const Schema* schema, const Type& type, const std::string& where, const std::string& what);

    /*!
     * Build form mappings of form body models ( \c anch::rest::FormMapper statements and warnings)
     */
    void buildFormMappings();
    // Endpoints (endpointGenerator.cpp) -

    // Endpoints writing (endpointWriter.cpp) +
    /*!
     * API name (service and client prefix)
     *
     * \return the API name
     */
    std::string apiName() const;

    /*!
     * C++ type of operation argument
     *
     * \param type the type
     * \param optional \c std::optional argument
     *
     * \return the C++ type (values are passed by value, others by constant reference)
     */
    std::string argumentType(const Type& type, bool optional) const;

    /*!
     * Operation method declaration (without return type and class name)
     *
     * \param op the operation
     * \param defaults write the default values of the optional arguments
     * \param client client method (raw bodies are \c anch::rest::RawBody )
     *
     * \return the declaration
     */
    std::string signature(const Op& op, bool defaults, bool client) const;

    /*!
     * Operation result C++ type
     *
     * \param op the operation
     *
     * \return the C++ type
     */
    std::string resultType(const Op& op) const;

    /*!
     * Some operation has a raw body
     *
     * \return \c true when an operation has a raw body
     */
    bool hasRawBody() const;

    /*!
     * Write the documentation of an operation method
     *
     * \param out the output stream
     * \param op the operation
     * \param indent the indentation
     * \param client client method
     */
    void writeOperationDoc(std::ostream& out, const Op& op, const std::string& indent, bool client) const;

    /*!
     * Include directive of a form codec when operations use it
     *
     * \param multipart \c multipart/form-data codec, \c application/x-www-form-urlencoded otherwise
     *
     * \return the include directive, empty when the codec is not used
     */
    std::string formCodecInclude(bool multipart) const;

    /*!
     * Write the form mappers header ( \c anch::rest::FormMapper specializations)
     *
     * \param out the output stream
     */
    void writeFormsHeader(std::ostream& out) const;

    /*!
     * Write the form mappers source
     *
     * \param out the output stream
     */
    void writeFormsSource(std::ostream& out) const;

    /*!
     * Write the server header: service interface and its registration function
     *
     * \param out the output stream
     */
    void writeServerHeader(std::ostream& out) const;

    /*!
     * Write the server source: registration of the endpoints in anch-rest API
     *
     * \param out the output stream
     */
    void writeServerSource(std::ostream& out) const;

    /*!
     * Write the client header
     *
     * \param out the output stream
     */
    void writeClientHeader(std::ostream& out) const;

    /*!
     * Write the client source
     *
     * \param out the output stream
     */
    void writeClientSource(std::ostream& out) const;
    // Endpoints writing (endpointWriter.cpp) -
    // Methods -

  };

}  // anch::oas::detail

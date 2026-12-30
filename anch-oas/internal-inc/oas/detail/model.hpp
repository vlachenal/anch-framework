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

// Internal header: models and operations of the OpenAPI generator (not installed)

#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "oas/spec.hpp"

namespace anch::oas::detail {

  /*! Supported references prefix */
  inline const std::string SCHEMAS_REF = "#/components/schemas/";

  /*! \c multipart/form-data codec */
  inline const std::string MULTIPART_CODEC = "anch::rest::Multipart";

  /*! \c application/x-www-form-urlencoded codec */
  inline const std::string FORM_CODEC = "anch::rest::FormUrlEncoded";

  /*!
   * Unsupported schema: the model or the property is not generated
   */
  struct Unsupported {
    /*! Why the schema is not supported */
    std::string reason;
  };

  /*!
   * Property which is not generated (warning already reported)
   */
  struct Skipped {
    /*! Why the property is not generated */
    std::string reason;
  };

  /*! Container of a type */
  enum class Container {
    /*! Single value */
    NONE,
    /*! \c std::vector */
    VECTOR,
    /*! \c std::map with \c std::string keys */
    MAP
  };

  /*!
   * Resolved C++ type
   */
  struct Type {
    /*! Element C++ type (model, enumeration or primitive type) */
    std::string cpp;
    /*! Element is a generated model */
    bool model = false;
    /*! Element is a generated enumeration */
    bool enumeration = false;
    /*! Container */
    Container container = Container::NONE;
    /*! \c null is allowed */
    bool nullable = false;
    /*! Remark for documentation (format, allowed values) */
    std::string remark;
  };

  /*!
   * Body media type with its codec (form and XML bodies)
   */
  struct BodyContent {
    /*! Media type */
    std::string mediaType;
    /*! Codec */
    std::string codec;
    /*! Schema ( \c nullptr without schema) */
    const Schema* schema;
  };

  /*!
   * Model property with the model which declares it (\c allOf inheritance)
   */
  struct Property {
    /*! Property schema */
    const Schema* schema = nullptr;
    /*! Name of the model which declares the property */
    std::string owner;
  };

  /*!
   * Model properties after \c allOf merge
   */
  struct Composite {
    /*! Properties with their JSON names, in the order of the document (inherited properties first) */
    std::vector<std::pair<std::string,Property>> properties;
    /*! Required properties */
    std::set<std::string> required;
    /*! Additional properties */
    const anch::oas::AdditionalProperties* additional = nullptr;

    /*! Find a property */
    Property*
    find(const std::string& name) {
      for(auto& [json, property] : properties) {
	if(json == name) {
	  return &property;
	}
      }
      return nullptr;
    }

    /*! Add a property, or replace it at its place when it is already defined */
    void
    set(const std::string& name, const Property& property) {
      if(Property* current = find(name) ; current != nullptr) {
	*current = property;
      } else {
	properties.emplace_back(name, property);
      }
    }
  };

  /*!
   * Generated constraint (XML schemas)
   */
  struct Check {
    /*! OpenAPI keyword ( \c minLength , \c exclusiveMinimum , \c allowed for non string \c enum , ...) */
    std::string keyword;
    /*! Value as written in the document (number, pattern, format) */
    std::string value;
    /*! Allowed values as written in the document ( \c allowed ) */
    std::vector<std::string> values;
  };

  /*!
   * Model field
   */
  struct Field {
    /*! JSON property name */
    std::string json;
    /*! C++ member name */
    std::string member;
    /*! Type */
    Type type;
    /*! \c std::optional field */
    bool optional = false;
    /*! \c std::shared_ptr field (recursive model) */
    bool pointer = false;
    /*! File ( \c anch::rest::Part ) of a \c multipart/form-data body model: not mapped in JSON */
    bool part = false;
    /*! Required property ( \c anch::val::required ) */
    bool required = false;
    /*! Value constraints (C++ expressions) */
    std::vector<std::string> constraints;
    /*! XML field options (C++ expressions) */
    std::vector<std::string> xml;
    /*! XML attribute (XML schemas) */
    bool xmlAttribute = false;
    /*! XML name: items name of arrays (XML schemas) */
    std::string xmlName;
    /*! Wrapper of arrays (XML schemas) */
    std::string xmlWrapper;
    /*! XML namespace (XML schemas) */
    std::optional<std::string> xmlNs;
    /*! Constraints (XML schemas) */
    std::vector<anch::oas::detail::Check> checks;
    /*! Items constraints (XML schemas) */
    std::vector<anch::oas::detail::Check> itemsChecks;
    /*! Description */
    std::string description;
  };

  /*!
   * Model (structure)
   */
  struct Model {
    /*! Name */
    std::string name;
    /*! Description */
    std::string description;
    /*! Fields */
    std::vector<Field> fields;
    /*! Properties which have not been generated (with reason) */
    std::vector<std::string> skipped;
    /*! Root element name ( \c anch::xml::Element ) */
    std::string element;
    /*! Root element namespace */
    std::optional<std::string> elementNs;
  };

  /*!
   * Enumeration
   */
  struct Enumeration {
    /*! Name */
    std::string name;
    /*! Description */
    std::string description;
    /*! Values: JSON value and C++ identifier */
    std::vector<std::pair<std::string,std::string>> values;
  };

  /*!
   * Alias ( \c using )
   */
  struct Alias {
    /*! Name */
    std::string name;
    /*! Description */
    std::string description;
    /*! Type */
    Type type;
  };

  /*!
   * Field constraints
   */
  struct Constraints {
    /*! C++ expressions ( \c anch::val::minLength(1) , ...) */
    std::vector<std::string> code;
    /*! Documentation ( \c minLength \c 1 , ...) */
    std::vector<std::string> doc;
    /*! Constraints in the order of the code, without the items ones */
    std::vector<anch::oas::detail::Check> checks;
    /*! Constraints of the items of arrays and of the values of maps ( \c anch::val::items ) */
    std::vector<anch::oas::detail::Check> items;
  };

  /*!
   * Operation parameter (path or query)
   */
  struct OpParameter {
    /*! Parameter name in the request */
    std::string name;
    /*! C++ argument name */
    std::string arg;
    /*! Type */
    Type type;
    /*! Parameter is required */
    bool required = true;
    /*! Description */
    std::string description;
  };

  /*!
   * Form mapping of a model ( \c anch::rest::FormMapper )
   */
  struct FormMapping {
    /*! Model is used as \c multipart/form-data body (files and JSON parts), \c application/x-www-form-urlencoded otherwise */
    bool multipart = false;
    /*! \c toForm statements */
    std::vector<std::string> write;
    /*! \c fromForm statements */
    std::vector<std::string> read;
    /*! \c side argument is used */
    bool side = false;
  };

  /*!
   * Operation result kind
   */
  enum class ResultKind {
    /*! No content */
    VOID,
    /*! Serialized value */
    VALUE,
    /*! Serialized value or \c 404 ( \c std::optional ) */
    OPTIONAL,
    /*! Raw response ( \c anch::rest::Response ) */
    RESPONSE
  };

  /*!
   * Security of an operation (route rules of anch-rest)
   */
  struct OpSecurity {
    /*! No authentication required ( \c .anonymous() ) */
    bool anonymous = false;
    /*! Accepted anch-rest schemes ( \c .schemes() ): \c Basic , \c Bearer , API key scheme names */
    std::set<std::string> schemes;
    /*! Role requirements ( \c .requirements() ): scopes of each security requirement */
    std::vector<std::set<std::string>> requirements;
    /*! Documentation */
    std::string description;
  };

  /*!
   * Operation to generate
   */
  struct Op {
    /*! anch-rest method ( \c get , \c post , \c put , \c patch or \c del ) */
    std::string method;
    /*! Path pattern */
    std::string path;
    /*! C++ method name */
    std::string name;
    /*! Documentation */
    std::string description;
    /*! Operation is deprecated */
    bool deprecated = false;
    /*! Path parameters (pattern order) */
    std::vector<OpParameter> pathParameters;
    /*! Query parameters (required first) */
    std::vector<OpParameter> queryParameters;
    /*! Request body type (when operation has a body) */
    std::optional<Type> body;
    /*! Request body argument name */
    std::string bodyArg;
    /*! Request body codecs ( \c anch::codec::Json , \c anch::codec::Text ) */
    std::vector<std::string> consumes;
    /*! Request body description */
    std::string bodyDescription;
    /*! Request body is a raw stream (media types without codec): \c std::istream& server side,
     * \c anch::rest::RawBody client side */
    bool raw = false;
    /*! Content type sent by the client for raw bodies without content type */
    std::string rawContentType;
    /*! Result kind */
    ResultKind result = ResultKind::VOID;
    /*! Result type ( \c VALUE and \c OPTIONAL ) */
    Type resultType;
    /*! Result codecs */
    std::vector<std::string> produces;
    /*! Success status enumeration value ( \c CREATED , ...) when it is not the default one */
    std::string status;
    /*! Security (document or operation security requirements) */
    std::optional<OpSecurity> security;
  };

}  // anch::oas::detail

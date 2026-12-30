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
#include "oas/spec.hpp"

#include <iterator>
#include <sstream>
#include <stdexcept>

#include "oas/detail/yaml.hpp"
#include "json/json.hpp"
#include "json/lexer.hpp"
#include "json/numberScanner.hpp"
#include "json/primitiveMapper.hpp"

using anch::oas::AdditionalProperties;
using anch::oas::Components;
using anch::oas::Info;
using anch::oas::MediaTypeObject;
using anch::oas::Operation;
using anch::oas::Parameter;
using anch::oas::PathItem;
using anch::oas::Properties;
using anch::oas::RequestBody;
using anch::oas::ResponseObject;
using anch::oas::OpenAPI;
using anch::oas::Scalar;
using anch::oas::Schema;
using anch::oas::SecurityRequirement;
using anch::oas::SecurityRequirements;
using anch::oas::SecurityScheme;
using anch::oas::XmlObject;


namespace anch::json {

  // AdditionalProperties mapper: boolean or schema +
  template<>
  PrimitiveMapper<AdditionalProperties>::PrimitiveMapper():
    anch::json::GenericMapper<PrimitiveMapper<AdditionalProperties>,AdditionalProperties>() {
    // Nothing to do
  }

  template<>
  PrimitiveMapper<AdditionalProperties>::~PrimitiveMapper() {
    // Nothing to do
  }

  template<>
  void
  PrimitiveMapper<AdditionalProperties>::serializeValue(const AdditionalProperties& value,
							anch::json::WriterContext& context) const {
    if(value.schema) {
      anch::json::Factory<Schema>::getInstance().serialize(*value.schema, context);
    } else {
      anch::json::Factory<bool>::getInstance().serialize(value.allowed, context);
    }
  }

  template<>
  bool
  PrimitiveMapper<AdditionalProperties>::deserializeValue(AdditionalProperties& value,
							  anch::json::ReaderContext& context) const {
    char current = context.discard();
    context.back();
    if(current == 't' || current == 'f') {
      return anch::json::lexBoolean(value.allowed, context);
    }
    value.schema = std::make_shared<Schema>();
    return anch::json::Factory<Schema>::getInstance().deserialize(*value.schema, context);
  }

  template class PrimitiveMapper<AdditionalProperties>;
  // AdditionalProperties mapper: boolean or schema -

  // Properties mapper: object which keeps the order of its fields +
  template<>
  PrimitiveMapper<Properties>::PrimitiveMapper():
    anch::json::GenericMapper<PrimitiveMapper<Properties>,Properties>() {
    // Nothing to do
  }

  template<>
  PrimitiveMapper<Properties>::~PrimitiveMapper() {
    // Nothing to do
  }

  template<>
  void
  PrimitiveMapper<Properties>::serializeValue(const Properties& value, anch::json::WriterContext& context) const {
    context.beginObject();
    for(const auto& [name, schema] : value.entries) {
      context.writeField(name);
      anch::json::Factory<Schema>::getInstance().serialize(schema, context);
    }
    context.endObject();
  }

  template<>
  bool
  PrimitiveMapper<Properties>::deserializeValue(Properties& value, anch::json::ReaderContext& context) const {
    value.entries.clear();
    return anch::json::lexMap([&value](const std::string& name, anch::json::ReaderContext& ctxt) {
      Schema schema;
      if(anch::json::Factory<Schema>::getInstance().deserialize(schema, ctxt)) {
	value.entries.emplace_back(name, std::move(schema));
      }
    }, context);
  }

  template class PrimitiveMapper<Properties>;
  // Properties mapper: object which keeps the order of its fields -

  // Scalar mapper: any JSON value +
  template<>
  PrimitiveMapper<Scalar>::PrimitiveMapper():
    anch::json::GenericMapper<PrimitiveMapper<Scalar>,Scalar>() {
    // Nothing to do
  }

  template<>
  PrimitiveMapper<Scalar>::~PrimitiveMapper() {
    // Nothing to do
  }

  template<>
  void
  PrimitiveMapper<Scalar>::serializeValue(const Scalar& value, anch::json::WriterContext& context) const {
    if(value.kind == Scalar::Kind::STRING) {
      anch::json::Factory<std::string>::getInstance().serialize(value.text, context);
    } else {
      context.write(value.kind == Scalar::Kind::NUL ? std::string_view("null") : std::string_view(value.text));
    }
  }

  template<>
  bool
  PrimitiveMapper<Scalar>::deserializeValue(Scalar& value, anch::json::ReaderContext& context) const {
    char current = context.discard();
    switch(current) {
    case 'n': // lexNull expects 'n' to be consumed
      anch::json::lexNull(context);
      value.kind = Scalar::Kind::NUL;
      value.text = "null";
      return true;
    case anch::json::STRING_DELIMITER:
      context.back();
      value.kind = Scalar::Kind::STRING;
      return anch::json::lexString(value.text, context);
    case 't':
    case 'f':
      {
	context.back();
	bool boolean = false;
	value.kind = Scalar::Kind::BOOLEAN;
	bool res = anch::json::lexBoolean(boolean, context);
	value.text = boolean ? "true" : "false";
	return res;
      }
    case anch::json::OBJECT_BEGIN:
    case anch::json::ARRAY_BEGIN:
      context.back();
      value.kind = Scalar::Kind::OTHER;
      anch::json::lexUnknown(context);
      return true;
    default:
      {
	// Number is kept as written in the document (no conversion: integers bounds can be greater than 2^53)
	std::string_view chars = anch::json::scanNumber(context, anch::json::isNumberChar);
	if(!anch::json::isJsonNumber(chars)) {
	  throw anch::json::MappingError(anch::json::ErrorCode::INVALID_FORMAT, context);
	}
	value.kind = Scalar::Kind::NUMBER;
	value.text = chars;
	return true;
      }
    }
  }

  template class PrimitiveMapper<Scalar>;
  // Scalar mapper: any JSON value -

}  // anch::json

// Objects mappers +
template<>
struct anch::Mapping<XmlObject> {
  static void
  registerObject(anch::ObjectMapper<XmlObject> auto& mapper) {
    mapper
      .registerField("name", &XmlObject::name)
      .registerField("namespace", &XmlObject::uri)
      .registerField("prefix", &XmlObject::prefix)
      .registerField("attribute", &XmlObject::attribute)
      .registerField("wrapped", &XmlObject::wrapped)
      ;
  }
};

template<>
struct anch::Mapping<Schema> {
  static void
  registerObject(anch::ObjectMapper<Schema> auto& mapper) {
    mapper
      .registerField("$ref", &Schema::ref)
      .registerField("type", &Schema::type)
      .registerField("format", &Schema::format)
      .registerField("title", &Schema::title)
      .registerField("description", &Schema::description)
      .registerField("nullable", &Schema::nullable)
      .registerField("properties", &Schema::properties)
      .registerField("required", &Schema::required)
      .registerField("additionalProperties", &Schema::additionalProperties)
      .registerField("items", &Schema::items)
      .registerField("enum", &Schema::enumeration)
      .registerField("allOf", &Schema::allOf)
      .registerField("oneOf", &Schema::oneOf)
      .registerField("anyOf", &Schema::anyOf)
      .registerField("minLength", &Schema::minLength)
      .registerField("maxLength", &Schema::maxLength)
      .registerField("pattern", &Schema::pattern)
      .registerField("minimum", &Schema::minimum)
      .registerField("maximum", &Schema::maximum)
      .registerField("exclusiveMinimum", &Schema::exclusiveMinimum)
      .registerField("exclusiveMaximum", &Schema::exclusiveMaximum)
      .registerField("multipleOf", &Schema::multipleOf)
      .registerField("minItems", &Schema::minItems)
      .registerField("maxItems", &Schema::maxItems)
      .registerField("uniqueItems", &Schema::uniqueItems)
      .registerField("minProperties", &Schema::minProperties)
      .registerField("maxProperties", &Schema::maxProperties)
      .registerField("xml", &Schema::xml)
      ;
  }
};

template<>
struct anch::Mapping<MediaTypeObject> {
  static void
  registerObject(anch::ObjectMapper<MediaTypeObject> auto& mapper) {
    mapper
      .registerField("schema", &MediaTypeObject::schema)
      ;
  }
};

template<>
struct anch::Mapping<Parameter> {
  static void
  registerObject(anch::ObjectMapper<Parameter> auto& mapper) {
    mapper
      .registerField("$ref", &Parameter::ref)
      .registerField("name", &Parameter::name)
      .registerField("in", &Parameter::in)
      .registerField("description", &Parameter::description)
      .registerField("required", &Parameter::required)
      .registerField("schema", &Parameter::schema)
      ;
  }
};

template<>
struct anch::Mapping<RequestBody> {
  static void
  registerObject(anch::ObjectMapper<RequestBody> auto& mapper) {
    mapper
      .registerField("$ref", &RequestBody::ref)
      .registerField("description", &RequestBody::description)
      .registerField("required", &RequestBody::required)
      .registerField("content", &RequestBody::content)
      ;
  }
};

template<>
struct anch::Mapping<ResponseObject> {
  static void
  registerObject(anch::ObjectMapper<ResponseObject> auto& mapper) {
    mapper
      .registerField("$ref", &ResponseObject::ref)
      .registerField("description", &ResponseObject::description)
      .registerField("content", &ResponseObject::content)
      ;
  }
};

// Security requirement: object of arrays of strings +
namespace {

  /*!
   * Security requirements mapper: array of objects whose members are arrays of scopes
   */
  class SecurityRequirementsMapper: public anch::json::GenericMapper<SecurityRequirementsMapper, SecurityRequirements> {
  public:
    /*! \ref SecurityRequirementsMapper constructor */
    SecurityRequirementsMapper(): anch::json::GenericMapper<SecurityRequirementsMapper, SecurityRequirements>() {
      // Nothing to do
    }

    /*!
     * Write security requirements (not used: documents are read only)
     *
     * \param value the security requirements
     * \param context the writer context
     */
    void
    serializeValue(const SecurityRequirements& value, anch::json::WriterContext& context) const {
      context.beginArray();
      for(const SecurityRequirement& requirement : value.requirements) {
	context.next();
	context.beginObject();
	for(const auto& [name, scopes] : requirement.schemes) {
	  context.writeField(name); // writes the separator
	  context.beginArray();
	  for(const std::string& scope : scopes) {
	    context.next();
	    context.writeString(scope);
	  }
	  context.endArray();
	}
	context.endObject();
      }
      context.endArray();
    }

    /*!
     * Read security requirements
     *
     * \param value the security requirements
     * \param context the reader context
     *
     * \return \c false when the value is \c null
     */
    bool
    deserializeValue(SecurityRequirements& value, anch::json::ReaderContext& context) const {
      value.requirements.clear();
      return anch::json::lexArray([&value](anch::json::ReaderContext& ctx) {
	SecurityRequirement& requirement = value.requirements.emplace_back();
	if(!anch::json::lexMap([&requirement](const std::string& name, anch::json::ReaderContext& member) {
	  std::vector<std::string>& scopes = requirement.schemes[name];
	  anch::json::lexArray([&scopes](anch::json::ReaderContext& item) {
	    std::string scope;
	    if(!anch::json::lexString(scope, item)) {
	      throw anch::json::MappingError(anch::json::ErrorCode::INVALID_FORMAT, item, "Scope can not be null");
	    }
	    scopes.push_back(std::move(scope));
	    return true;
	  }, member);
	}, ctx)) {
	  throw anch::json::MappingError(anch::json::ErrorCode::INVALID_FORMAT, ctx, "Security requirement can not be null");
	}
	return true;
      }, context);
    }
  };

}

template<>
class anch::json::Factory<SecurityRequirements> {
public:
  static const auto&
  getInstance() {
    static SecurityRequirementsMapper instance;
    return instance;
  }
};
// Security requirement -

template<>
struct anch::Mapping<SecurityScheme> {
  static void
  registerObject(anch::ObjectMapper<SecurityScheme> auto& mapper) {
    mapper
      .registerField("type", &SecurityScheme::type)
      .registerField("scheme", &SecurityScheme::scheme)
      .registerField("bearerFormat", &SecurityScheme::bearerFormat)
      .registerField("name", &SecurityScheme::name)
      .registerField("in", &SecurityScheme::in)
      .registerField("description", &SecurityScheme::description)
      ;
  }
};

template<>
struct anch::Mapping<Operation> {
  static void
  registerObject(anch::ObjectMapper<Operation> auto& mapper) {
    mapper
      .registerField("operationId", &Operation::operationId)
      .registerField("summary", &Operation::summary)
      .registerField("description", &Operation::description)
      .registerField("deprecated", &Operation::deprecated)
      .registerField("parameters", &Operation::parameters)
      .registerField("requestBody", &Operation::requestBody)
      .registerField("responses", &Operation::responses)
      .registerField("security", &Operation::security)
      ;
  }
};

template<>
struct anch::Mapping<PathItem> {
  static void
  registerObject(anch::ObjectMapper<PathItem> auto& mapper) {
    mapper
      .registerField("parameters", &PathItem::parameters)
      .registerField("get", &PathItem::get)
      .registerField("put", &PathItem::put)
      .registerField("post", &PathItem::post)
      .registerField("delete", &PathItem::del)
      .registerField("patch", &PathItem::patch)
      .registerField("head", &PathItem::head)
      .registerField("options", &PathItem::options)
      .registerField("trace", &PathItem::trace)
      ;
  }
};

template<>
struct anch::Mapping<Info> {
  static void
  registerObject(anch::ObjectMapper<Info> auto& mapper) {
    mapper
      .registerField("title", &Info::title)
      .registerField("version", &Info::version)
      ;
  }
};

template<>
struct anch::Mapping<Components> {
  static void
  registerObject(anch::ObjectMapper<Components> auto& mapper) {
    mapper
      .registerField("schemas", &Components::schemas)
      .registerField("parameters", &Components::parameters)
      .registerField("requestBodies", &Components::requestBodies)
      .registerField("responses", &Components::responses)
      .registerField("securitySchemes", &Components::securitySchemes)
      ;
  }
};

template<>
struct anch::Mapping<OpenAPI> {
  static void
  registerObject(anch::ObjectMapper<OpenAPI> auto& mapper) {
    mapper
      .registerField("openapi", &OpenAPI::openapi)
      .registerField("info", &OpenAPI::info)
      .registerField("paths", &OpenAPI::paths)
      .registerField("components", &OpenAPI::components)
      .registerField("security", &OpenAPI::security)
      ;
  }
};
// Objects mappers -

Properties::Properties() = default;

Properties::Properties(const Properties&) = default;

Properties::Properties(Properties&&) noexcept = default;

Properties::~Properties() = default;

Properties&
Properties::operator=(const Properties&) = default;

Properties&
Properties::operator=(Properties&&) noexcept = default;

bool
Properties::empty() const noexcept {
  return entries.empty();
}

std::size_t
Properties::size() const noexcept {
  return entries.size();
}

const Schema*
Properties::find(std::string_view name) const noexcept {
  for(const auto& [key, schema] : entries) { // few properties: linear search
    if(key == name) {
      return &schema;
    }
  }
  return nullptr;
}

namespace {

  /*!
   * Read a JSON document
   *
   * \param input the input stream
   *
   * \return the document
   *
   * \throw anch::json::MappingError invalid JSON or document structure
   */
  OpenAPI
  readJson(std::istream& input) {
    anch::json::MappingOptions options;
    options.deserialize_ignore_unknown_field = true; // only models keywords are mapped
    options.deserialize_max_discard_char = -1;       // documents are usually indented
    return anch::json::deserialize<OpenAPI>(input, options);
  }

  /*!
   * Read a YAML document: it is converted to JSON
   *
   * \param yaml the text of the document
   *
   * \return the document
   *
   * \throw anch::yaml::MappingError invalid YAML or document structure
   * \throw std::invalid_argument anch-oas has been built without anch-yaml
   */
  OpenAPI
  readYaml(std::string_view yaml) {
    std::istringstream json(anch::oas::detail::yamlToJson(yaml));
    try {
      return readJson(json);
    } catch(const anch::json::MappingError& error) {
      anch::oas::detail::throwYamlError(yaml, error);
    }
  }

}

OpenAPI
anch::oas::parse(std::istream& input) {
  // Format: a JSON document starts with '{'. The white spaces before the first character are kept for YAML
  // (indentation, positions of the errors).
  std::string text;
  int first = input.peek();
  while(first == ' ' || first == '\t' || first == '\n' || first == '\r') {
    text += static_cast<char>(input.get());
    first = input.peek();
  }
  OpenAPI api;
  if(first == anch::json::OBJECT_BEGIN || first == std::istream::traits_type::eof()) {
    api = readJson(input);
  } else {
    text.append(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    api = readYaml(text);
  }
  if(api.openapi.empty()) {
    throw std::invalid_argument("Not an OpenAPI 3.0 document: 'openapi' field not found (Swagger 2.0 documents are not supported)");
  }
  if(!api.openapi.starts_with("3.0.")) {
    throw std::invalid_argument("Unsupported OpenAPI version " + api.openapi + ": only 3.0.x documents are supported");
  }
  return api;
}

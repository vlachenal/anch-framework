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
#include "oas/detail/generator.hpp"

#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <optional>
#include <utility>

using anch::oas::GeneratorError;
using anch::oas::Operation;
using anch::oas::Parameter;
using anch::oas::PathItem;
using anch::oas::RequestBody;
using anch::oas::SecurityRequirement;
using anch::oas::SecurityScheme;
using anch::oas::ResponseObject;
using anch::oas::Schema;
using anch::oas::detail::Container;
using anch::oas::detail::Field;
using anch::oas::detail::FORM_CODEC;
using anch::oas::detail::FormMapping;
using anch::oas::detail::MULTIPART_CODEC;
using anch::oas::detail::Model;
using anch::oas::detail::Generator;
using anch::oas::detail::Op;
using anch::oas::detail::OpParameter;
using anch::oas::detail::OpSecurity;
using anch::oas::detail::ResultKind;
using anch::oas::detail::Type;
using anch::oas::detail::Unsupported;


namespace {

  /*! Parameters references prefix */
  const std::string PARAMETERS_REF = "#/components/parameters/";

  /*! Request bodies references prefix */
  const std::string REQUEST_BODIES_REF = "#/components/requestBodies/";

  /*! Responses references prefix */
  const std::string RESPONSES_REF = "#/components/responses/";

  /*! JSON codec */
  const std::string JSON_CODEC = "anch::codec::Json";

  /*! Text codec */
  const std::string TEXT_CODEC = "anch::codec::Text";

  /*! \c application/xml codec (anch-codec-xml) */
  const std::string XML_CODEC = "anch::codec::Xml";

  /*! \c text/xml codec (anch-codec-xml) */
  const std::string XML_TEXT_CODEC = "anch::codec::XmlText";

  /*! Types which can be path and query parameters ( \c anch::rest::ParamConverter ) */
  const std::set<std::string> PARAMETER_TYPES = {"std::string", "int32_t", "int64_t", "float", "double", "bool", "anch::UUID"};

  /*! anch-rest success statuses */
  const std::map<int,std::string> SUCCESS_STATUSES = {
    {200, "OK"}, {201, "CREATED"}, {202, "ACCEPTED"}, {203, "NON_AUTHORITATIVE_INFORMATION"}, {204, "NO_CONTENT"},
    {205, "RESET_CONTENT"}, {206, "PARTIAL_CONTENT"}, {207, "MULTI_STATUS"}, {208, "ALREADY_REPORTED"}, {226, "IM_USED"}
  };

  /*!
   * Codec of media type
   *
   * \param mediaType the media type (parameters are ignored)
   *
   * \return the codec, empty when media type is not supported
   */
  std::string
  codecOf(const std::string& mediaType) {
    const std::string type = anch::oas::detail::baseMediaType(mediaType);
    if(type == "application/json") {
      return JSON_CODEC;
    }
    if(type == "text/plain") {
      return TEXT_CODEC;
    }
    if(type == "application/xml") {
      return XML_CODEC;
    }
    if(type == "text/xml") {
      return XML_TEXT_CODEC;
    }
    if(type == "multipart/form-data") {
      return MULTIPART_CODEC;
    }
    if(type == "application/x-www-form-urlencoded") {
      return FORM_CODEC;
    }
    return std::string();
  }

  /*!
   * Check if two schemas are the same: same object or same reference
   */
  bool
  sameSchema(const Schema* left, const Schema* right) {
    return left == right || (left != nullptr && right != nullptr && left->ref.has_value() && left->ref == right->ref);
  }

  /*!
   * Check if a codec is an XML codec
   */
  bool
  isXmlCodec(const std::string& codec) {
    return codec == XML_CODEC || codec == XML_TEXT_CODEC;
  }

  /*!
   * Success status code ( \c 2xx , \c 2XX is \c 200 )
   *
   * \param code the response code
   *
   * \return the status code, \c 0 when it is not a success status
   */
  int
  successCode(const std::string& code) {
    if(code == "2XX" || code == "2xx") {
      return 200;
    }
    if(code.size() != 3 || code[0] != '2' || !anch::oas::detail::isDigit(code[1]) || !anch::oas::detail::isDigit(code[2])) {
      return 0;
    }
    return std::stoi(code);
  }

  /*!
   * Name of a reference
   *
   * \param ref the reference
   * \param prefix the expected prefix
   *
   * \return the referenced name
   *
   * \throw Unsupported reference outside prefix
   */
  std::string
  referenceName(const std::string& ref, const std::string& prefix) {
    if(!ref.starts_with(prefix)) {
      throw Unsupported{"reference '" + ref + "' (only '" + prefix + "' references are supported)"};
    }
    return anch::oas::detail::decodePointer(ref.substr(prefix.size()));
  }

}

const Parameter&
Generator::parameter(const Parameter& param) const {
  if(!param.ref.has_value()) {
    return param;
  }
  std::string name = referenceName(param.ref.value(), PARAMETERS_REF);
  auto iter = _api.components.parameters.find(name);
  if(iter == _api.components.parameters.end()) {
    throw GeneratorError("Unknown reference '" + param.ref.value() + "'");
  }
  return iter->second;
}

void
Generator::collectOperations() {
  for(const auto& [path, item] : _api.paths) {
    for(const auto& [method, operation] : std::initializer_list<std::pair<std::string,const std::optional<Operation>*>>{
	{"get", &item.get}, {"put", &item.put}, {"post", &item.post}, {"delete", &item.del}, {"patch", &item.patch},
	{"head", &item.head}, {"options", &item.options}, {"trace", &item.trace}}) {
      if(!operation->has_value()) {
	continue;
      }
      std::string where = "paths." + path + "." + method;
      if(method == "head" || method == "options" || method == "trace") {
	warn(where, "HEAD, OPTIONS and TRACE methods (HEAD is served by GET routes)");
	continue;
      }
      try {
	_operations.push_back(buildOperation(method, path, item, operation->value()));
	_operationNames.insert(_operations.back().name);
      } catch(const Unsupported& error) {
	warn(where, error.reason);
      } catch(const GeneratorError& error) {
	throw GeneratorError(where + ": " + error.what());
      }
    }
  }
}

Op
Generator::buildOperation(const std::string& method, const std::string& path, const PathItem& item, const Operation& operation) {
  Op op;
  op.method = (method == "delete") ? "del" : method;
  op.path = path;
  op.deprecated = operation.deprecated.value_or(false);
  // Path pattern +
  std::vector<std::string> pathNames;
  std::string derived = method; // name derived from method and path when operationId is missing
  std::size_t begin = 0;
  while(begin < path.size()) {
    std::size_t end = path.find('/', begin + 1);
    std::string segment = path.substr(begin + 1, (end == std::string::npos ? path.size() : end) - begin - 1);
    if(segment.starts_with('{') && segment.ends_with('}') && segment.size() > 2
       && segment.find_first_of("{}", 1) == segment.size() - 1) {
      pathNames.push_back(segment.substr(1, segment.size() - 2));
      derived += "By" + pascal(pathNames.back());
    } else if(segment.find_first_of("{}") != std::string::npos) {
      throw Unsupported{"path segment '" + segment + "' (anch-rest parameters are whole segments)"};
    } else if(!segment.empty()) {
      derived += pascal(segment);
    }
    if(end == std::string::npos) {
      break;
    }
    begin = end;
  }
  // Path pattern -
  // Name and documentation +
  // camelCase name ( \c get-pet and \c get_pet → \c getPet ), C++ keywords and macros get a \c _ suffix
  std::string name = pascal(operation.operationId.value_or(derived));
  if(!name.empty() && isUpper(name[0])) {
    name[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[0])));
  }
  name = memberName(name);
  while(_operationNames.contains(name)) {
    name += '_';
  }
  op.name = name;
  if(!operation.operationId.has_value()) {
    _warnings.push_back("paths." + path + "." + method + ": operationId is missing, method is named " + name);
  }
  op.description = document(operation.summary.value_or(""), operation.description.value_or(""));
  op.security = buildSecurity("paths." + path + "." + method, operation);
  // Name and documentation -
  // Parameters (operation parameters override path item parameters) +
  std::vector<const Parameter*> parameters;
  auto addParameter = [&](const Parameter& declared) {
    const Parameter& param = parameter(declared);
    for(const Parameter*& found : parameters) {
      if(found->name == param.name && found->in == param.in) {
	found = &param;
	return;
      }
    }
    parameters.push_back(&param);
  };
  for(const Parameter& param : item.parameters) {
    addParameter(param);
  }
  for(const Parameter& param : operation.parameters) {
    addParameter(param);
  }
  std::set<std::string> args = {"request", "service", "call", "body", "contentType"};
  auto argName = [&args](const std::string& base) {
    std::string res = memberName(base);
    while(args.contains(res)) {
      res += '_';
    }
    args.insert(res);
    return res;
  };
  auto parameterType = [&](const Parameter& param) {
    if(!param.schema.has_value()) {
      throw Unsupported{param.in + " parameter '" + param.name + "' without schema"};
    }
    Type type = resolve(param.schema.value(), pascal(name) + pascal(param.name));
    if(type.container != Container::NONE || type.model || type.enumeration || !PARAMETER_TYPES.contains(type.cpp)) {
      throw Unsupported{param.in + " parameter '" + param.name + "' of type " + cppType(type, false, false)
			+ " (anch-rest parameters are strings, numbers, booleans and UUID)"};
    }
    return type;
  };
  for(const std::string& pathName : pathNames) {
    auto found = std::find_if(parameters.begin(), parameters.end(), [&pathName](const Parameter* param) {
      return param->in == "path" && param->name == pathName;
    });
    if(found == parameters.end()) {
      throw Unsupported{"path parameter '" + pathName + "' is not declared"};
    }
    op.pathParameters.push_back(OpParameter{pathName, argName(pathName), parameterType(**found), true, (*found)->description.value_or("")});
  }
  std::vector<OpParameter> optionalQuery;
  for(const Parameter* param : parameters) {
    if(param->in == "query") {
      OpParameter query{param->name, argName(param->name), parameterType(*param), param->required.value_or(false), param->description.value_or("")};
      (query.required ? op.queryParameters : optionalQuery).push_back(std::move(query));
    } else if(param->in == "header" || param->in == "cookie") {
      constraintWarning("paths." + path + "." + method, param->in + " parameter '" + param->name + "' is not generated");
    } else if(param->in == "path" && std::find(pathNames.begin(), pathNames.end(), param->name) == pathNames.end()) {
      throw Unsupported{"path parameter '" + param->name + "' is not in path"};
    }
  }
  op.queryParameters.insert(op.queryParameters.end(), optionalQuery.begin(), optionalQuery.end());
  // Parameters -
  // Request body +
  if(operation.requestBody.has_value()) {
    const RequestBody* body = &operation.requestBody.value();
    if(body->ref.has_value()) {
      std::string bodyName = referenceName(body->ref.value(), REQUEST_BODIES_REF);
      auto found = _api.components.requestBodies.find(bodyName);
      if(found == _api.components.requestBodies.end()) {
	throw GeneratorError("Unknown reference '" + body->ref.value() + "'");
      }
      body = &found->second;
    }
    const Schema* schema = nullptr;
    bool text = false;
    bool json = false;
    std::vector<BodyContent> forms; // multipart/form-data first
    std::vector<BodyContent> xmls;
    for(const auto& [mediaType, content] : body->content) {
      std::string codec = codecOf(mediaType);
      if(codec == JSON_CODEC && content.schema.has_value()) {
	schema = &content.schema.value();
	json = true;
	op.consumes.insert(op.consumes.begin(), JSON_CODEC);
      } else if(codec == TEXT_CODEC) {
	text = true;
	if(schema == nullptr && content.schema.has_value()) {
	  schema = &content.schema.value();
	}
      } else if(isXmlCodec(codec) && content.schema.has_value() && xmlBody(content.schema.value())) {
	xmls.push_back(BodyContent{mediaType, codec, &content.schema.value()});
      } else if(codec == MULTIPART_CODEC || codec == FORM_CODEC) {
	BodyContent form{mediaType, codec, content.schema.has_value() ? &content.schema.value() : nullptr};
	forms.insert(codec == MULTIPART_CODEC ? forms.begin() : forms.end(), std::move(form));
      }
    }
    if(!json && !xmls.empty()) { // XML schema before text one
      schema = xmls.front().schema;
    }
    const std::string where = "paths." + path + "." + method;
    // Media types without codec, JSON and text without schema, no media type (*/*): raw stream
    std::vector<std::string> rawTypes;
    for(const auto& [mediaType, content] : body->content) {
      const std::string codec = codecOf(mediaType);
      if(codec.empty() || ((codec == TEXT_CODEC || codec == JSON_CODEC) && !content.schema.has_value())
	 || (isXmlCodec(codec) && !(content.schema.has_value() && xmlBody(content.schema.value())))) {
	rawTypes.push_back(mediaType);
      }
    }
    Type type;
    if(schema == nullptr && forms.empty()) {
      op.raw = true;
      op.bodyArg = "body";
      op.bodyDescription = body->description.value_or("");
      const bool single = rawTypes.size() == 1 && rawTypes.front().find('*') == std::string::npos;
      op.rawContentType = single ? rawTypes.front() : std::string("application/octet-stream");
    } else {
      if(schema == nullptr && !forms.empty()) {
	// Form body: model of the first form media type with schema, anch::rest::Form without schema
	for(const BodyContent& form : forms) {
	  if(form.schema != nullptr) {
	    schema = form.schema;
	    break;
	  }
	}
	if(schema == nullptr) {
	  type.cpp = "anch::rest::Form";
	  _rawForm = true;
	} else {
	  type = resolve(*schema, pascal(name) + "Request");
	  if(!type.model || type.container != Container::NONE) {
	    throw Unsupported{"form request body which is not an object"};
	  }
	}
      } else {
	type = resolve(*schema, pascal(name) + "Request");
	addXmlCodecs(op.consumes, xmls, schema, type, where, "request body");
	if(text && type.cpp == "std::string" && type.container == Container::NONE && !type.model && !type.enumeration) {
	  op.consumes.push_back(TEXT_CODEC);
	}
	if(op.consumes.empty()) {
	  throw Unsupported{"text/plain request body which is not a string"};
	}
      }
      // Form codecs with the same body type
      for(const BodyContent& form : forms) {
	const bool mapped = type.model && type.container == Container::NONE;
	if(form.schema == nullptr ? (type.cpp == "anch::rest::Form" || mapped) : (mapped && sameSchema(form.schema, schema))) {
	  op.consumes.push_back(form.codec);
	  _formCodecs.insert(form.codec);
	  if(mapped) {
	    FormMapping& mapping = _forms[type.cpp];
	    mapping.multipart = mapping.multipart || form.codec == MULTIPART_CODEC;
	  }
	} else {
	  _warnings.push_back(where + ": " + form.mediaType + " request body is ignored (its schema is not the one of the other media types)");
	}
      }
      op.body = type;
      op.bodyArg = "body";
      op.bodyDescription = body->description.value_or("");
    }
  }
  // Request body -
  // Responses +
  std::vector<std::pair<int,const ResponseObject*>> successes;
  bool notFound = false;
  for(const auto& [code, declared] : operation.responses) {
    const ResponseObject* response = &declared;
    if(response->ref.has_value()) {
      std::string responseName = referenceName(response->ref.value(), RESPONSES_REF);
      auto found = _api.components.responses.find(responseName);
      if(found == _api.components.responses.end()) {
	throw GeneratorError("Unknown reference '" + response->ref.value() + "'");
      }
      response = &found->second;
    }
    if(code == "404") {
      notFound = true;
    }
    int success = successCode(code);
    if(success != 0) {
      successes.emplace_back(success, response);
    }
  }
  std::sort(successes.begin(), successes.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
  std::size_t withContent = static_cast<std::size_t>(std::count_if(successes.begin(), successes.end(), [](const auto& success) {
    return !success.second->content.empty();
  }));
  if(withContent == 0) { // no content: void
    op.result = ResultKind::VOID;
    if(!successes.empty() && successes.front().first != 204) {
      op.status = SUCCESS_STATUSES.at(successes.front().first);
    }
  } else if(successes.size() > 1) { // several success responses: raw response
    op.result = ResultKind::RESPONSE;
  } else {
    const auto& [code, response] = successes.front();
    const Schema* schema = nullptr;
    bool text = false;
    bool json = false;
    std::vector<BodyContent> xmls;
    for(const auto& [mediaType, content] : response->content) {
      std::string codec = codecOf(mediaType);
      if(codec == JSON_CODEC && content.schema.has_value()) {
	schema = &content.schema.value();
	json = true;
	op.produces.insert(op.produces.begin(), JSON_CODEC);
      } else if(codec == TEXT_CODEC) {
	text = true;
	if(schema == nullptr && content.schema.has_value()) {
	  schema = &content.schema.value();
	}
      } else if(isXmlCodec(codec) && content.schema.has_value() && xmlBody(content.schema.value())) {
	xmls.push_back(BodyContent{mediaType, codec, &content.schema.value()});
      }
    }
    if(!json && !xmls.empty()) { // XML schema before text one
      schema = xmls.front().schema;
    }
    if(schema == nullptr) { // other media types: raw response
      op.result = ResultKind::RESPONSE;
      op.produces.clear();
    } else {
      Type type = resolve(*schema, pascal(name) + "Response");
      addXmlCodecs(op.produces, xmls, schema, type, "paths." + path + "." + method, "response");
      if(text && type.cpp == "std::string" && type.container == Container::NONE && !type.model && !type.enumeration) {
	op.produces.push_back(TEXT_CODEC);
      }
      if(op.produces.empty()) {
	op.result = ResultKind::RESPONSE;
      } else {
	op.result = notFound ? ResultKind::OPTIONAL : ResultKind::VALUE;
	op.resultType = type;
	if(code != 200) {
	  op.status = SUCCESS_STATUSES.at(code);
	}
      }
    }
  }
  // Responses -
  return op;
}

void
Generator::buildFormMappings() {
  for(auto& [name, mapping] : _forms) {
    auto found = _models.find(name);
    if(found == _models.end()) {
      continue;
    }
    const Model& model = found->second;
    for(const Field& field : model.fields) {
      const std::string key = literal(field.json);
      const std::string member = "value." + field.member;
      Type element = field.type;
      element.cpp = qualified(field.type);
      const std::string cpp = cppType(element, false, field.pointer);
      const bool scalar = field.type.container != Container::MAP && !field.type.model && !field.type.enumeration
	&& PARAMETER_TYPES.contains(field.type.cpp);
      if(field.pointer) {
	warn(name + "." + field.json, "recursive model in form body");
	continue;
      }
      if(field.part) {
	mapping.write.push_back("anch::rest::addFormFile(form, " + key + ", " + member + ");");
	if(field.type.container == Container::VECTOR) {
	  mapping.read.push_back(member + " = anch::rest::formFiles(form, " + key + ");");
	} else {
	  mapping.read.push_back(member + " = anch::rest::" + (field.optional ? "formFile" : "requiredFormFile") + "(form, " + key + ");");
	}
      } else if(scalar) {
	mapping.write.push_back("anch::rest::addFormField(form, " + key + ", " + member + ");");
	if(field.type.container == Container::VECTOR) {
	  mapping.read.push_back(member + " = anch::rest::formFields<" + field.type.cpp + ">(form, " + key + ");");
	} else {
	  mapping.read.push_back(member + " = anch::rest::" + (field.optional ? "formField" : "requiredFormField") + "<" + field.type.cpp
				 + ">(form, " + key + ");");
	}
      } else if(mapping.multipart && (field.type.model || field.type.container != Container::NONE)) {
	// Objects and arrays: application/json parts
	mapping.side = true;
	if(field.optional) {
	  mapping.write.push_back("if(" + member + ") {\n  anch::rest::addJsonFormField(form, " + key + ", *" + member + ", side);\n}");
	  mapping.read.push_back(member + " = anch::rest::jsonFormField<" + cpp + ">(form, " + key + ", side);");
	} else {
	  mapping.write.push_back("anch::rest::addJsonFormField(form, " + key + ", " + member + ", side);");
	  if(field.required) {
	    mapping.read.push_back(member + " = anch::rest::requiredJsonFormField<" + cpp + ">(form, " + key + ", side);");
	  } else {
	    mapping.read.push_back(member + " = anch::rest::jsonFormField<" + cpp + ">(form, " + key + ", side).value_or(" + cpp + "());");
	  }
	}
      } else {
	warn(name + "." + field.json, "form field of type " + cppType(field.type, false, false) + " (form fields are strings, numbers, "
	     "booleans, UUID and files, multipart/form-data objects and arrays are JSON parts)");
      }
    }
    if(_options.constraints) {
      mapping.read.push_back("anch::rest::checkFormConstraints(value, side);");
      mapping.side = true;
    }
  }
}

void
Generator::addXmlCodecs(std::vector<std::string>& codecs, const std::vector<BodyContent>& xmls, const Schema* schema,
			const Type& type, const std::string& where, const std::string& what) {
  for(const BodyContent& xml : xmls) {
    if(!sameSchema(xml.schema, schema)) {
      _warnings.push_back(where + ": " + xml.mediaType + " " + what
			  + " is ignored (its schema is not the one of the other media types)");
    } else if(!type.model) {
      _warnings.push_back(where + ": " + xml.mediaType + " " + what
			  + " is ignored (XML bodies are objects or collections of objects)");
    } else {
      codecs.push_back(xml.codec);
      _xmlCodecs.insert(xml.codec);
    }
  }
}

bool
Generator::xmlBody(const Schema& schema) const {
  if(!_xml) {
    return false;
  }
  if(schema.ref.has_value()) {
    const auto found = _componentTypes.find(componentName(schema.ref.value()));
    return found != _componentTypes.end() && _modelNames.contains(found->second);
  }
  if(isModel(schema)) {
    return true;
  }
  if(schema.items) {
    return xmlBody(*schema.items);
  }
  return schema.additionalProperties.has_value() && schema.additionalProperties->schema
    && schema.properties.empty() && xmlBody(*schema.additionalProperties->schema);
}

std::optional<OpSecurity>
Generator::buildSecurity(const std::string& where, const Operation& operation) {
  const std::optional<anch::oas::SecurityRequirements>& security = operation.security.has_value() ? operation.security : _api.security;
  if(!security.has_value()) {
    return std::nullopt;
  }
  const std::vector<SecurityRequirement>* requirements = &security->requirements;
  OpSecurity result;
  // No requirement or empty requirement ( {} ): authentication is optional
  if(requirements->empty() || std::any_of(requirements->begin(), requirements->end(), [](const SecurityRequirement& requirement) {
    return requirement.schemes.empty();
  })) {
    result.anonymous = true;
    result.description = "Security: anonymous callers accepted";
    return result;
  }
  std::vector<std::string> alternatives;
  bool withoutScope = false;
  for(const SecurityRequirement& requirement : *requirements) {
    if(requirement.schemes.size() > 1) {
      throw Unsupported{"security requirement with several schemes (every scheme required at once)"};
    }
    const auto& [name, scopes] = *requirement.schemes.begin();
    auto iter = _api.components.securitySchemes.find(name);
    if(iter == _api.components.securitySchemes.end()) {
      throw GeneratorError("security scheme '" + name + "' is not declared in components.securitySchemes");
    }
    const SecurityScheme& scheme = iter->second;
    std::string httpScheme = scheme.scheme.value_or("");
    std::transform(httpScheme.begin(), httpScheme.end(), httpScheme.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if(scheme.type == "http" && httpScheme == "basic") {
      result.schemes.insert("Basic");
    } else if((scheme.type == "http" && httpScheme == "bearer") || scheme.type == "oauth2" || scheme.type == "openIdConnect") {
      result.schemes.insert("Bearer");
    } else if(scheme.type == "apiKey") {
      const std::string in = scheme.in.value_or("");
      if(!scheme.name.has_value() || (in != "header" && in != "query" && in != "cookie")) {
	throw GeneratorError("security scheme '" + name + "': apiKey without name or with invalid location '" + in + "'");
      }
      result.schemes.insert(name);
    } else {
      throw Unsupported{"security scheme '" + name + "' of type " + scheme.type + (httpScheme.empty() ? "" : " " + httpScheme)};
    }
    result.requirements.emplace_back(scopes.begin(), scopes.end());
    withoutScope = withoutScope || scopes.empty();
    alternatives.push_back(commentSafe(name) + (scopes.empty() ? std::string() : " (" + commentSafe(join(scopes, ", ")) + ")"));
  }
  // A requirement without scope accepts every authenticated caller of the accepted schemes
  if(withoutScope) {
    if(std::any_of(result.requirements.begin(), result.requirements.end(), [](const auto& roles) { return !roles.empty(); })) {
      if(_options.strict) {
	throw GeneratorError(where + ": scopes are not checked (another security requirement has no scope)");
      }
      _warnings.push_back(where + ": scopes are not checked (another security requirement has no scope)");
    }
    result.requirements.clear();
  }
  result.description = "Security: " + join(alternatives, " or ");
  return result;
}

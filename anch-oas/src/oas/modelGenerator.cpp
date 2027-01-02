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
#include "oas/modelGenerator.hpp"

#include "oas/detail/generator.hpp"

#include <algorithm>
#include <functional>
#include <sstream>
#include <utility>

using anch::oas::GeneratedModels;
using anch::oas::GeneratorError;
using anch::oas::ModelOptions;
using anch::oas::OpenAPI;
using anch::oas::Schema;
using anch::oas::detail::Constraints;
using anch::oas::detail::Container;
using anch::oas::detail::Field;
using anch::oas::detail::Generator;
using anch::oas::detail::Model;
using anch::oas::detail::Type;


// Constructors +
GeneratorError::GeneratorError(const std::string& message): std::runtime_error(message) {
  // Nothing to do
}

Generator::Generator(const OpenAPI& api, const ModelOptions& options): _api(api), _options(options) {
  // Nothing to do
}
// Constructors -

GeneratedModels
anch::oas::generateModels(const OpenAPI& api, const ModelOptions& options) {
  Generator generator(api, options);
  return generator.generate();
}

GeneratedModels
Generator::generate() {
  checkOptions();
  const auto& schemas = _api.components.schemas;
  // Reserve components names first: inline schemas get other names +
  for(const auto& [name, schema] : schemas) {
    _componentTypes[name] = uniqueName(pascal(name));
    _componentOfType[_componentTypes[name]] = name;
  }
  _xml = _options.xml.value_or(_options.xsd || usesXml());
  // Reserve components names first: inline schemas get other names -
  // Models and enumerations +
  for(const auto& [name, schema] : schemas) {
    const std::string& type = _componentTypes[name];
    if(isModel(schema)) {
      _modelNames.insert(type);
      _pending.emplace_back(type, &schema);
    } else if(isStringEnum(schema)) {
      addEnum(type, schema);
    }
  }
  // Models and enumerations -
  // Aliases +
  for(const auto& [name, schema] : schemas) {
    const std::string& type = _componentTypes[name];
    if(_modelNames.contains(type) || _enums.contains(type)) {
      continue;
    }
    try {
      _aliases.push_back(Alias{type, describe(schema), resolveComponent(name)});
    } catch(const Unsupported& error) {
      warn("components.schemas." + name, error.reason);
    } catch(const GeneratorError& error) {
      throw GeneratorError("components.schemas." + name + ": " + error.what());
    }
  }
  // Aliases -
  // Operations (inline schemas of bodies and responses are models) +
  if(_options.server || _options.client) {
    collectOperations();
  }
  // Operations -
  // Models (inline models are added while building) +
  for(std::size_t i = 0 ; i < _pending.size() ; ++i) {
    auto [name, schema] = _pending[i];
    buildModel(name, *schema);
  }
  // Models -
  std::vector<std::string> order = sortModels();
  buildFormMappings();
  GeneratedModels res;
  std::ostringstream header;
  writeHeader(header, order);
  res.header = header.str();
  std::ostringstream source;
  writeSource(source);
  res.source = source.str();
  if(_options.server || _options.client) {
    std::ostringstream formsHeader;
    writeFormsHeader(formsHeader);
    res.formsHeader = formsHeader.str();
    std::ostringstream formsSource;
    writeFormsSource(formsSource);
    res.formsSource = formsSource.str();
  }
  if(_options.server) {
    std::ostringstream serverHeader;
    writeServerHeader(serverHeader);
    res.serverHeader = serverHeader.str();
    std::ostringstream serverSource;
    writeServerSource(serverSource);
    res.serverSource = serverSource.str();
  }
  if(_options.client) {
    std::ostringstream clientHeader;
    writeClientHeader(clientHeader);
    res.clientHeader = clientHeader.str();
    std::ostringstream clientSource;
    writeClientSource(clientSource);
    res.clientSource = clientSource.str();
  }
  if(_options.xsd) {
    generateSchemas(order, res);
  }
  res.warnings = _warnings;
  return res;
}

void
Generator::checkOptions() const {
  if(_options.xsd && !_options.xml.value_or(true)) {
    throw GeneratorError("XML schemas need the XML representation of the models (xml option)");
  }
  if(_options.name.empty() || _options.name.find_first_of("/\\") != std::string::npos) {
    throw GeneratorError("Invalid file name '" + _options.name + "'");
  }
  std::size_t cur = 0;
  do {
    std::size_t pos = _options.ns.find("::", cur);
    std::string part = _options.ns.substr(cur, pos == std::string::npos ? std::string::npos : pos - cur);
    if(!isIdentifier(part)) {
      throw GeneratorError("Invalid namespace '" + _options.ns + "'");
    }
    if(pos == std::string::npos) {
      break;
    }
    cur = pos + 2;
  } while(true);
  if(!_options.api.empty() && !isIdentifier(_options.api)) {
    throw GeneratorError("Invalid API name '" + _options.api + "'");
  }
}

void
Generator::warn(const std::string& path, const std::string& reason) {
  if(_options.strict) {
    throw GeneratorError(path + ": " + reason);
  }
  _warnings.push_back(path + ": " + reason + ": not generated");
}

void
Generator::constraintWarning(const std::string& path, const std::string& reason) {
  if(_options.strict) {
    throw GeneratorError(path + ": " + reason);
  }
  addWarning(path + ": " + reason);
}

void
Generator::addWarning(std::string warning) {
  if(std::find(_warnings.begin(), _warnings.end(), warning) == _warnings.end()) {
    _warnings.push_back(std::move(warning));
  }
}

bool
Generator::usesXml() const {
  std::function<bool(const Schema&)> schemaXml = [&schemaXml](const Schema& schema) -> bool {
    if(schema.xml.has_value()) {
      return true;
    }
    for(const auto& [name, property] : schema.properties.entries) {
      if(schemaXml(property)) {
	return true;
      }
    }
    if((schema.items && schemaXml(*schema.items))
       || (schema.additionalProperties.has_value() && schema.additionalProperties->schema
	   && schemaXml(*schema.additionalProperties->schema))) {
      return true;
    }
    for(const auto* compositions : {&schema.allOf, &schema.oneOf, &schema.anyOf}) {
      for(const Schema& sub : *compositions) {
	if(schemaXml(sub)) {
	  return true;
	}
      }
    }
    return false;
  };
  const auto contentXml = [&schemaXml](const std::map<std::string,anch::oas::MediaTypeObject>& content) -> bool {
    for(const auto& [mediaType, media] : content) {
      if(isXmlMediaType(mediaType) || (media.schema.has_value() && schemaXml(media.schema.value()))) {
	return true;
      }
    }
    return false;
  };
  for(const auto& [name, schema] : _api.components.schemas) {
    if(schemaXml(schema)) {
      return true;
    }
  }
  for(const auto& [name, body] : _api.components.requestBodies) {
    if(contentXml(body.content)) {
      return true;
    }
  }
  for(const auto& [name, response] : _api.components.responses) {
    if(contentXml(response.content)) {
      return true;
    }
  }
  for(const auto& [path, item] : _api.paths) {
    for(const std::optional<anch::oas::Operation>* operation : {&item.get, &item.put, &item.post, &item.del,
								 &item.patch, &item.head, &item.options, &item.trace}) {
      if(!operation->has_value()) {
	continue;
      }
      if(operation->value().requestBody.has_value() && contentXml(operation->value().requestBody->content)) {
	return true;
      }
      for(const auto& [code, response] : operation->value().responses) {
	if(contentXml(response.content)) {
	  return true;
	}
      }
    }
  }
  return false;
}

std::string
Generator::uniqueName(const std::string& base) {
  std::string name = base;
  for(int i = 2 ; _names.contains(name) ; ++i) {
    name = base + std::to_string(i);
  }
  _names.insert(name);
  return name;
}

bool
Generator::isBinary(const Schema& schema) {
  if(schema.type == "array" && schema.items) {
    return isBinary(*schema.items);
  }
  return schema.type == "string" && schema.format == "binary";
}

bool
Generator::isModel(const Schema& schema) {
  if(schema.ref || !schema.oneOf.empty() || !schema.anyOf.empty()) {
    return false;
  }
  if(!schema.allOf.empty()) {
    return true;
  }
  if(schema.type.has_value() && schema.type.value() != "object") {
    return false;
  }
  // Object without properties and without additional properties is an empty model
  return !schema.properties.empty()
    || (schema.additionalProperties.has_value() && !schema.additionalProperties->allowed);
}

bool
Generator::isStringEnum(const Schema& schema) {
  if(schema.enumeration.empty() || (schema.type.has_value() && schema.type.value() != "string")) {
    return false;
  }
  bool string = false;
  for(const Scalar& value : schema.enumeration) {
    if(value.kind == Scalar::Kind::STRING) {
      string = true;
    } else if(value.kind != Scalar::Kind::NUL) {
      return false;
    }
  }
  return string;
}

bool
Generator::hasNull(const Schema& schema) {
  if(schema.nullable.value_or(false)) {
    return true;
  }
  for(const Scalar& value : schema.enumeration) {
    if(value.kind == Scalar::Kind::NUL) {
      return true;
    }
  }
  return false;
}

void
Generator::addEnum(const std::string& name, const Schema& schema) {
  Enumeration enumeration;
  enumeration.name = name;
  enumeration.description = describe(schema);
  std::set<std::string> values;
  std::set<std::string> identifiers;
  for(const Scalar& value : schema.enumeration) {
    if(value.kind != Scalar::Kind::STRING || !values.insert(value.text).second) {
      continue;
    }
    std::string base = enumValueName(value.text);
    std::string identifier = base;
    for(int i = 2 ; identifiers.contains(identifier) ; ++i) {
      identifier = base + "_" + std::to_string(i);
    }
    identifiers.insert(identifier);
    enumeration.values.emplace_back(value.text, identifier);
  }
  _enums[name] = std::move(enumeration);
}

void
Generator::buildModel(const std::string& name, const Schema& schema) {
  Model model;
  model.name = name;
  model.description = describe(schema);
  // Root element: name of the xml object, of the component, or of the model for inline models
  auto component = _componentOfType.find(name);
  model.element = (schema.xml.has_value() && schema.xml->name.has_value()) ? schema.xml->name.value()
    : (component != _componentOfType.end() ? component->second : name);
  if(schema.xml.has_value()) {
    model.elementNs = schema.xml->uri;
    if(_xml && schema.xml->prefix.has_value()) {
      _warnings.push_back(name + ": xml prefix is ignored (anch-xml chooses the prefixes)");
    }
  }
  Composite composite;
  std::set<const Schema*> path;
  try {
    merge(schema, name, composite, path);
  } catch(const Unsupported& error) {
    warn(name, error.reason);
    model.skipped.push_back("allOf: " + error.reason);
  } catch(const GeneratorError& error) {
    throw GeneratorError(name + ": " + error.what());
  }
  if(composite.additional != nullptr && composite.additional->schema && !composite.properties.empty()) {
    warn(name + ".additionalProperties", "additional properties of model with properties");
    model.skipped.push_back("additionalProperties: additional properties of model with properties");
  }
  for(const std::string& required : composite.required) {
    if(composite.find(required) == nullptr) {
      constraintWarning(name, "required property '" + required + "' is not defined in properties");
    }
  }
  std::set<std::string> members;
  for(const auto& [json, property] : composite.properties) {
    try {
      Field field;
      field.json = json;
      field.type = resolveProperty(json, property);
      auto form = _forms.find(name);
      if(form != _forms.end() && form->second.multipart && isBinary(*property.schema)) {
	// File of multipart body: anch::rest::Part keeps file name and media type
	field.type.cpp = "anch::rest::Part";
	field.type.remark = "File (multipart/form-data part)";
	field.part = true;
	_parts = true;
      }
      std::string member = memberName(json);
      while(members.contains(member) || _names.contains(member)) {
	member += '_';
      }
      members.insert(member);
      field.member = member;
      bool nullable = field.type.nullable || property.schema->nullable.value_or(false);
      field.required = composite.required.contains(json);
      field.optional = (field.type.container == Container::NONE) && (!field.required || nullable);
      const Constraints& constraints = field.part ? Constraints{} : propertyConstraints(*property.schema, field.type, property.owner + "." + json);
      field.constraints = constraints.code;
      field.checks = constraints.checks;
      field.itemsChecks = constraints.items;
      if(!field.part) {
	field.xml = xmlOptions(json, *property.schema, field, property.owner + "." + json);
      }
      std::string remark = field.type.remark;
      if(!constraints.doc.empty()) {
	remark += (remark.empty() ? "" : "\n") + std::string("Constraints: ") + join(constraints.doc, ", ");
      }
      field.description = document(describe(*property.schema), remark);
      model.fields.push_back(std::move(field));
    } catch(const Skipped& skipped) {
      model.skipped.push_back(json + ": " + skipped.reason);
    }
  }
  _models[name] = std::move(model);
}

std::vector<std::string>
Generator::sortModels() {
  std::map<std::string,std::size_t> index;
  std::map<std::string,std::size_t> low;
  std::set<std::string> onStack;
  std::vector<std::string> stack;
  std::vector<std::vector<std::string>> components;
  std::size_t counter = 0;
  std::function<void(const std::string&)> visit = [&](const std::string& name) {
    index[name] = low[name] = counter++;
    stack.push_back(name);
    onStack.insert(name);
    for(const Field& field : _models.at(name).fields) {
      if(!field.type.model) {
	continue;
      }
      const std::string& next = field.type.cpp;
      if(!index.contains(next)) {
	visit(next);
	low[name] = std::min(low[name], low[next]);
      } else if(onStack.contains(next)) {
	low[name] = std::min(low[name], index[next]);
      }
    }
    if(low[name] == index[name]) {
      std::vector<std::string> component;
      std::string item;
      do {
	item = stack.back();
	stack.pop_back();
	onStack.erase(item);
	component.push_back(item);
      } while(item != name);
      components.push_back(std::move(component));
    }
  };
  for(const auto& [name, model] : _models) {
    if(!index.contains(name)) {
      visit(name);
    }
  }
  // Tarjan gives components in reverse topological order: dependencies first +
  std::vector<std::string> order;
  for(std::vector<std::string>& component : components) {
    std::set<std::string> members(component.begin(), component.end());
    std::sort(component.begin(), component.end());
    for(const std::string& name : component) {
      for(Field& field : _models.at(name).fields) {
	if(field.type.model && field.type.container == Container::NONE && members.contains(field.type.cpp)) {
	  field.pointer = true;
	  field.optional = false;
	}
      }
      order.push_back(name);
    }
  }
  // Tarjan gives components in reverse topological order: dependencies first -
  return order;
}

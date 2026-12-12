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
#include "generator.hpp"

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


std::string
Generator::componentName(const std::string& ref) const {
  if(!ref.starts_with(SCHEMAS_REF)) {
    throw Unsupported{"reference '" + ref + "' (only '" + SCHEMAS_REF + "' references are supported)"};
  }
  std::string name = decodePointer(ref.substr(SCHEMAS_REF.size()));
  if(!_api.components.schemas.contains(name)) {
    throw GeneratorError("Unknown reference '" + ref + "'");
  }
  return name;
}

Type
Generator::resolveComponent(const std::string& name) {
  auto found = _aliasTypes.find(name);
  if(found != _aliasTypes.end()) {
    return found->second;
  }
  auto error = _aliasErrors.find(name);
  if(error != _aliasErrors.end()) {
    throw Unsupported{error->second};
  }
  if(!_resolving.insert(name).second) {
    throw Unsupported{"recursive reference '" + SCHEMAS_REF + name + "' (only models can be recursive)"};
  }
  try {
    Type type = resolve(_api.components.schemas.at(name), _componentTypes.at(name));
    _resolving.erase(name);
    _aliasTypes[name] = type;
    return type;
  } catch(const Unsupported& unsupported) {
    _resolving.erase(name);
    _aliasErrors[name] = unsupported.reason;
    throw;
  } catch(...) {
    _resolving.erase(name);
    throw;
  }
}

Type
Generator::resolve(const Schema& schema, const std::string& name) {
  // Reference +
  if(schema.ref.has_value()) {
    std::string component = componentName(schema.ref.value());
    const std::string& type = _componentTypes.at(component);
    if(_modelNames.contains(type)) {
      return generatedType(type, true, false);
    }
    if(_enums.contains(type)) {
      return generatedType(type, false, hasNull(_api.components.schemas.at(component)));
    }
    return resolveComponent(component);
  }
  // Reference -
  if(!schema.oneOf.empty() || !schema.anyOf.empty()) {
    throw Unsupported{"oneOf / anyOf composition (polymorphism is not supported by anch-json)"};
  }
  // Inline model or enumeration +
  if(isModel(schema)) {
    std::string type = uniqueName(name);
    _modelNames.insert(type);
    _pending.emplace_back(type, &schema);
    return generatedType(type, true, hasNull(schema));
  }
  if(isStringEnum(schema)) {
    std::string type = uniqueName(name);
    addEnum(type, schema);
    return generatedType(type, false, hasNull(schema));
  }
  // Inline model or enumeration -
  std::string kind = schema.type.value_or((schema.properties.empty() && !schema.additionalProperties.has_value()) ? "" : "object");
  bool nullable = schema.nullable.value_or(false);
  // Containers +
  if(kind == "array") {
    if(!schema.items) {
      throw Unsupported{"array without items"};
    }
    Type item = resolve(*schema.items, name + "Item");
    if(item.container != Container::NONE) {
      throw Unsupported{"array of arrays or maps (nested containers are not supported by anch-json)"};
    }
    item.container = Container::VECTOR;
    item.nullable = nullable;
    return item;
  }
  if(kind == "object") {
    if(schema.additionalProperties.has_value() && schema.additionalProperties->schema) {
      Type value = resolve(*schema.additionalProperties->schema, name + "Value");
      if(value.container != Container::NONE) {
	throw Unsupported{"map of arrays or maps (nested containers are not supported by anch-json)"};
      }
      value.container = Container::MAP;
      value.nullable = nullable;
      return value;
    }
    throw Unsupported{"free-form object (anch-json has no generic JSON value type)"};
  }
  // Containers -
  // Primitives +
  Type type;
  type.nullable = nullable;
  std::string format = schema.format.value_or("");
  if(kind == "string") {
    if(format == "uuid" && _options.uuid) {
      type.cpp = "anch::UUID";
      _uuid = true;
    } else if(format == "date-time" && _options.date) {
      type.cpp = "anch::date::DateTime";
      _date = true;
    } else if(format == "date" && _options.date) {
      type.cpp = "anch::date::Date";
      _date = true;
    } else if(format == "time" && _options.date) {
      type.cpp = "anch::date::OffsetTime";
      _date = true;
    } else {
      type.cpp = "std::string";
    }
  } else if(kind == "integer") {
    type.cpp = (format == "int32") ? "int32_t" : "int64_t";
  } else if(kind == "number") {
    type.cpp = (format == "float") ? "float" : "double";
  } else if(kind == "boolean") {
    type.cpp = "bool";
  } else if(kind.empty()) {
    throw Unsupported{"schema without type (any value)"};
  } else {
    throw Unsupported{"type '" + kind + "'"};
  }
  if(!format.empty()) {
    type.remark = "Format: " + format;
  }
  if(!schema.enumeration.empty()) {
    std::string values;
    for(const Scalar& value : schema.enumeration) {
      values += (values.empty() ? "" : ", ") + (value.kind == Scalar::Kind::STRING ? literal(value.text) : value.text);
    }
    type.remark += (type.remark.empty() ? "" : "\n") + std::string("Allowed values: ") + values;
  }
  return type;
  // Primitives -
}

void
Generator::merge(const Schema& schema, const std::string& owner, Composite& result, std::set<const Schema*>& path) {
  if(!path.insert(&schema).second) {
    throw Unsupported{"recursive allOf composition"};
  }
  for(const Schema& sub : schema.allOf) {
    const Schema* target = &sub;
    std::string subOwner = owner;
    if(sub.ref.has_value()) {
      std::string component = componentName(sub.ref.value());
      target = &_api.components.schemas.at(component);
      subOwner = _componentTypes.at(component);
    }
    if(!target->oneOf.empty() || !target->anyOf.empty()) {
      throw Unsupported{"allOf with oneOf / anyOf composition (polymorphism is not supported by anch-json)"};
    }
    merge(*target, subOwner, result, path);
  }
  for(const auto& [name, property] : schema.properties.entries) {
    result.set(name, Property{&property, owner});
  }
  result.required.insert(schema.required.begin(), schema.required.end());
  if(schema.additionalProperties.has_value()) {
    result.additional = &schema.additionalProperties.value();
  }
  path.erase(&schema);
}

Type
Generator::resolveProperty(const std::string& json, const Property& property) {
  auto found = _resolved.find(property.schema);
  if(found != _resolved.end()) {
    return found->second;
  }
  auto unsupported = _unsupported.find(property.schema);
  if(unsupported != _unsupported.end()) {
    throw Skipped{unsupported->second};
  }
  std::string path = property.owner + "." + json;
  try {
    Type type = resolve(*property.schema, property.owner + pascal(json));
    _resolved[property.schema] = type;
    return type;
  } catch(const Unsupported& error) {
    _unsupported[property.schema] = error.reason;
    warn(path, error.reason);
    throw Skipped{error.reason};
  } catch(const GeneratorError& error) {
    throw GeneratorError(path + ": " + error.what());
  }
}

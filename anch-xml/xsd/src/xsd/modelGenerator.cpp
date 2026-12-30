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
#include "xsd/detail/models.hpp"

#include <algorithm>
#include <filesystem>
#include <format>
#include <functional>
#include <sstream>

using anch::xsd::GeneratorError;
using anch::xsd::QName;
using anch::xsd::SchemaSet;
using anch::xsd::TypeRef;
using anch::xsd::WhiteSpace;
using anch::xsd::detail::models::Category;
using anch::xsd::detail::models::Enumeration;
using anch::xsd::detail::models::Field;
using anch::xsd::detail::models::Generator;
using anch::xsd::detail::models::Kind;
using anch::xsd::detail::models::Model;
using anch::xsd::detail::models::Scalar;
using anch::xsd::detail::models::Shape;
using anch::xsd::detail::models::Unsupported;

anch::xsd::GeneratorError::GeneratorError(const std::string& message): std::runtime_error(message) {
  // Nothing to do
}

Generator::Generator(const SchemaSet& schemas, const anch::xsd::ModelOptions& options): _schemas(schemas), _options(options) {
  // Nothing to do
}

anch::xsd::GeneratedModels
Generator::generate() {
  for(const auto& [uri, schema] : _schemas.schemas()) { // named types keep their name
    for(const anch::xsd::ComplexType& type : schema.complexTypes) {
      _reserved.emplace(QName{uri, type.name}, uniqueName(pascal(type.name)));
    }
  }
  for(const auto& [uri, schema] : _schemas.schemas()) {
    for(const anch::xsd::Element& element : schema.elements) {
      global(QName{uri, element.name});
    }
    for(const anch::xsd::ComplexType& type : schema.complexTypes) {
      named(QName{uri, type.name});
    }
    for(const anch::xsd::SimpleType& type : schema.simpleTypes) {
      try {
	resolveSimple(TypeRef{QName{uri, type.name}, {}, {}}, pascal(type.name));
      } catch(const Unsupported& unsupported) {
	unsupportedWarning("simpleType " + type.name, unsupported.reason);
      }
    }
  }
  for(auto& [name, model] : _models) {
    if(!model.element) { // named type without global element: anch::xsd::generate names it by its element
      for(const auto& [qname, modelName] : _namedModels) {
	if(modelName == name) {
	  model.element = std::make_pair(qname.local, qname.uri);
	  model.contexts.insert(qname.uri);
	}
      }
    }
  }
  for(const QName& name : _simpleGlobals) {
    if(!_references.contains(name)) {
      warn("element " + name.local, "global element of a simple type: not generated (root elements are objects)");
    }
  }
  const std::vector<std::string> order = sort();
  for(auto& [name, model] : _models) { // members named as types
    for(Field& field : model.fields) {
      while(_names.contains(field.member)) {
	field.member += '_';
      }
    }
  }
  anch::xsd::GeneratedModels res;
  std::ostringstream header;
  writeHeader(header, order);
  res.header = header.str();
  std::ostringstream source;
  writeBanner(source);
  source << "#include \"" << _options.name << ".hpp\"\n";
  res.source = source.str();
  res.warnings = std::move(_warnings);
  return res;
}

void
Generator::unsupportedWarning(const std::string& path, const std::string& reason) {
  if(_options.strict) {
    throw GeneratorError(path + ": " + reason);
  }
  _warnings.push_back(path + ": " + reason);
}

void
Generator::warn(const std::string& path, const std::string& reason) {
  _warnings.push_back(path + ": " + reason);
}

std::string
Generator::uniqueName(const std::string& base) {
  std::string name = base;
  for(std::size_t index = 2 ; _names.contains(name) || isKeyword(name) || isMacro(name) ; ++index) {
    name = base + std::to_string(index);
  }
  _names.insert(name);
  return name;
}

void
Generator::global(const QName& name) {
  const anch::xsd::Element& element = *_schemas.element(name);
  const std::string path = "element " + name.local;
  try {
    const std::optional<std::string> model = modelOf(element.type, name.uri, pascal(name.local), path, &name);
    if(!model) {
      resolveSimple(element.type, pascal(name.local)); // checked, enumerations of its references
      _simpleGlobals.push_back(name);
      return;
    }
    Model& res = _models.at(*model);
    res.contexts.insert(name.uri);
    if(!res.element) {
      res.element = std::make_pair(name.local, name.uri);
    } else {
      warn(path, "type of the global element '" + res.element->first + "': anch::xml::Element<" + res.name
	   + "> is not generated for this one");
    }
  } catch(const Unsupported& unsupported) {
    unsupportedWarning(path, unsupported.reason);
  }
}

std::string
Generator::named(const QName& name) {
  auto iter = _namedModels.find(name);
  if(iter != _namedModels.end()) {
    return iter->second;
  }
  const anch::xsd::ComplexType* type = _schemas.complexType(name);
  if(type == nullptr) {
    throw GeneratorError("complex type {" + name.uri + "}" + name.local + " is not found");
  }
  const std::string model = _reserved.at(name);
  _namedModels.emplace(name, model);
  build(model, *type, name.uri, "complexType " + name.local);
  return model;
}

std::optional<std::string>
Generator::modelOf(const TypeRef& ref, const std::string& uri, const std::string& hint, const std::string& path,
		   const QName* global) {
  if(ref.complex) {
    if(global != nullptr) {
      auto iter = _globalModels.find(*global);
      if(iter != _globalModels.end()) {
	return iter->second;
      }
    }
    const std::string model = uniqueName(hint);
    if(global != nullptr) {
      _globalModels.emplace(*global, model);
    }
    build(model, *ref.complex, uri, path);
    return model;
  }
  if(ref.simple) {
    return std::nullopt;
  }
  if(ref.name.empty() || (ref.name.uri == anch::xsd::XS_URI && ref.name.local == "anyType")) {
    throw Unsupported{"element without type (xs:anyType) is not supported"};
  }
  if(_schemas.complexType(ref.name) != nullptr) {
    return named(ref.name);
  }
  return std::nullopt;
}

void
Generator::build(const std::string& name, const anch::xsd::ComplexType& type, const std::string& uri,
		 const std::string& path) {
  Model& model = _models[name];
  model.name = name;
  model.description = type.documentation;
  model.target = uri;
  model.building = true;
  _modelOrder.push_back(name);
  std::vector<Field> fields;
  std::vector<std::string> skipped;
  std::set<std::string> members;
  const auto add = [&fields, &members](Field field) {
    const std::string base = field.member;
    for(std::size_t index = 2 ; members.contains(field.member) ; ++index) {
      field.member = base + std::to_string(index);
    }
    members.insert(field.member);
    fields.push_back(std::move(field));
  };
  if(type.simpleContent) {
    // Simple content: base attributes and text +
    const anch::xsd::ComplexType* base = _schemas.complexType(type.base);
    if(base != nullptr) {
      if(!base->simpleContent) {
	throw GeneratorError(path + ": simple content extension of a type without simple content");
      }
      const std::string baseModel = named(type.base);
      if(_models.at(baseModel).building) {
	throw GeneratorError(path + ": complex type derives from itself");
      }
      for(const Field& field : _models.at(baseModel).fields) {
	add(field);
      }
    } else {
      try {
	const Scalar scalar = resolveSimple(TypeRef{type.base, {}, {}}, name + "Value");
	Field text;
	text.xml = "value";
	text.member = "value";
	text.kind = Kind::TEXT;
	scalarField(text, scalar, path + "/text()");
	add(std::move(text));
      } catch(const Unsupported& unsupported) {
	unsupportedWarning(path + "/text()", unsupported.reason);
	skipped.push_back("text(): " + unsupported.reason);
      }
    }
    // Simple content: base attributes and text -
  } else if(!type.base.empty() && !(type.base.uri == anch::xsd::XS_URI && type.base.local == "anyType")) {
    // Extension: base fields copied +
    const std::string baseModel = named(type.base);
    if(_models.at(baseModel).building) {
      throw GeneratorError(path + ": complex type derives from itself");
    }
    if(_schemas.complexType(type.base)->simpleContent) {
      throw GeneratorError(path + ": complex content extension of a simple content type");
    }
    for(const Field& field : _models.at(baseModel).fields) {
      add(field);
    }
    // Extension: base fields copied -
  }
  for(const anch::xsd::Element& element : type.sequence) {
    const std::string local = element.ref.empty() ? element.name : element.ref.local;
    try {
      add(this->element(element, uri, name, path + "/" + local));
    } catch(const Unsupported& unsupported) {
      unsupportedWarning(path + "/" + local, unsupported.reason);
      skipped.push_back(local + ": " + unsupported.reason);
    }
  }
  for(const anch::xsd::Attribute& attribute : type.attributes) {
    const std::string local = attribute.ref.empty() ? attribute.name : attribute.ref.local;
    try {
      add(this->attribute(attribute, uri, name, path + "/@" + local));
    } catch(const Unsupported& unsupported) {
      unsupportedWarning(path + "/@" + local, unsupported.reason);
      skipped.push_back("@" + local + ": " + unsupported.reason);
    }
  }
  Model& res = _models.at(name);
  res.fields = std::move(fields);
  res.skipped = std::move(skipped);
  res.building = false;
}

void
Generator::scalarField(Field& field, const Scalar& scalar, const std::string& path) {
  field.cpp = scalar.cpp;
  field.scalar = scalar;
  field.collapse = scalar.collapse && scalar.cpp == "std::string";
  field.itemConstraints = scalar.constraints;
  for(const std::string& lost : scalar.lost) {
    warn(path, lost);
  }
  if(scalar.category == Category::BOOLEAN || scalar.category == Category::INTEGER
     || scalar.category == Category::FLOAT || !scalar.enumeration.empty()) {
    field.initializer = "{}";
  }
}

Field
Generator::attribute(const anch::xsd::Attribute& attribute, const std::string& uri, const std::string& owner,
		     const std::string& path) {
  Field field;
  field.kind = Kind::ATTRIBUTE;
  const anch::xsd::Attribute* declaration = &attribute;
  std::string typeUri = uri;
  if(!attribute.ref.empty()) {
    declaration = _schemas.attribute(attribute.ref);
    if(declaration == nullptr) {
      throw GeneratorError(path + ": attribute {" + attribute.ref.uri + "}" + attribute.ref.local + " is not found");
    }
    field.xml = attribute.ref.local;
    field.uri = attribute.ref.uri;
    typeUri = attribute.ref.uri;
  } else {
    field.xml = attribute.name;
    field.uri = attribute.qualified ? uri : std::string();
  }
  field.member = memberName(field.xml);
  field.description = declaration->documentation.empty() ? attribute.documentation : declaration->documentation;
  const Scalar scalar = resolveSimple(declaration->type, owner + pascal(field.xml));
  scalarField(field, scalar, path);
  field.required = attribute.required;
  const std::optional<std::string> defaultValue = attribute.defaultValue ? attribute.defaultValue
    : declaration->defaultValue;
  if(!field.required && !defaultValue) {
    field.shape = Shape::OPTIONAL;
    field.initializer.clear();
  } else if(defaultValue) {
    const std::optional<std::string> init = initializer(scalar, *defaultValue);
    if(init) {
      field.initializer = *init;
    } else {
      warn(path, "default value '" + *defaultValue + "' is not generated");
    }
  }
  if(attribute.fixed || declaration->fixed) {
    warn(path, "fixed value is not checked");
  }
  return field;
}

const anch::xsd::Element*
Generator::mapValue(const anch::xsd::Element& element, const std::string& uri, const std::string& elementUri) {
  if(!element.type.complex || element.maxOccurs != 1 || element.nillable) {
    return nullptr;
  }
  const anch::xsd::ComplexType& map = *element.type.complex;
  if(map.simpleContent || !map.base.empty() || !map.attributes.empty() || map.sequence.size() != 1) {
    return nullptr;
  }
  const anch::xsd::Element& entry = map.sequence.front();
  const std::string entryUri = entry.qualified ? uri : std::string();
  if(!entry.ref.empty() || entry.name != "entry" || entryUri != elementUri || entry.maxOccurs == 1
     || entry.nillable || !entry.type.complex) {
    return nullptr;
  }
  const anch::xsd::ComplexType& content = *entry.type.complex;
  if(content.simpleContent || !content.base.empty() || !content.attributes.empty() || content.sequence.size() != 2) {
    return nullptr;
  }
  const anch::xsd::Element& key = content.sequence[0];
  const anch::xsd::Element& value = content.sequence[1];
  const QName string{std::string(anch::xsd::XS_URI), "string"};
  for(const anch::xsd::Element* item : {&key, &value}) {
    if(!item->ref.empty() || (item->qualified ? uri : std::string()) != elementUri || item->minOccurs != 1
       || item->maxOccurs != 1) {
      return nullptr;
    }
  }
  if(key.name != "key" || value.name != "value" || key.nillable || !(key.type.name == string)) {
    return nullptr;
  }
  return &value;
}

const anch::xsd::Element*
Generator::wrappedItem(const anch::xsd::Element& element, const std::string& uri, const std::string& elementUri) {
  if(!element.type.complex || element.maxOccurs != 1 || element.nillable) {
    return nullptr;
  }
  const anch::xsd::ComplexType& wrapper = *element.type.complex;
  if(wrapper.simpleContent || !wrapper.base.empty() || !wrapper.attributes.empty() || wrapper.sequence.size() != 1) {
    return nullptr;
  }
  const anch::xsd::Element& item = wrapper.sequence.front();
  if(!item.ref.empty() || (item.qualified ? uri : std::string()) != elementUri || item.maxOccurs == 1) {
    return nullptr;
  }
  return &item;
}

void
Generator::value(Field& field, const anch::xsd::Element& declaration, const std::string& uri, const std::string& hint,
		 const std::string& path, const QName* global) {
  const std::optional<std::string> model = modelOf(declaration.type, uri, hint, path, global);
  if(model) {
    field.cpp = *model;
    field.model = *model;
    _models.at(*model).contexts.insert(field.uri);
    return;
  }
  scalarField(field, resolveSimple(declaration.type, hint), path);
}

Field
Generator::element(const anch::xsd::Element& particle, const std::string& uri, const std::string& owner,
		   const std::string& path) {
  Field field;
  const anch::xsd::Element* declaration = &particle;
  std::string declarationUri = uri;
  std::optional<QName> global;
  if(!particle.ref.empty()) {
    declaration = _schemas.element(particle.ref);
    if(declaration == nullptr) {
      throw GeneratorError(path + ": element {" + particle.ref.uri + "}" + particle.ref.local + " is not found");
    }
    field.xml = particle.ref.local;
    field.uri = particle.ref.uri;
    declarationUri = particle.ref.uri;
    global = particle.ref;
    _references.insert(particle.ref);
  } else {
    field.xml = particle.name;
    field.uri = particle.qualified ? uri : std::string();
  }
  field.member = memberName(field.xml);
  field.description = declaration->documentation.empty() ? particle.documentation : declaration->documentation;
  const std::size_t minOccurs = particle.minOccurs;
  const std::optional<std::size_t> maxOccurs = particle.maxOccurs;
  const std::string hint = global ? pascal(global->local) : owner + pascal(field.xml);
  if(maxOccurs != 1) {
    // Repeated element +
    field.shape = Shape::VECTOR;
    field.itemOptional = declaration->nillable;
    value(field, *declaration, declarationUri, hint, path, global ? &*global : nullptr);
    field.initializer.clear();
    field.collapse = false; // as anch::xsd::generate: collections items are strings
    field.required = minOccurs > 0;
    if(_options.constraints && minOccurs > 1) {
      field.constraints.push_back("anch::val::minItems(" + std::to_string(minOccurs) + ")");
    }
    if(_options.constraints && maxOccurs) {
      field.constraints.push_back("anch::val::maxItems(" + std::to_string(*maxOccurs) + ")");
    }
    if(declaration->defaultValue || declaration->fixed) {
      warn(path, "default and fixed values of repeated elements are not generated");
    }
    return field;
    // Repeated element -
  }
  field.required = minOccurs > 0;
  if(!global) {
    if(const anch::xsd::Element* mapped = mapValue(*declaration, uri, field.uri) ; mapped != nullptr) {
      // Map +
      const anch::xsd::Element& entry = declaration->type.complex->sequence.front();
      field.shape = Shape::MAP;
      field.itemOptional = mapped->nillable;
      value(field, *mapped, uri, hint + "Value", path + "/entry/value", nullptr);
      field.initializer.clear();
      field.collapse = false;
      if(_options.constraints && entry.minOccurs > 0) {
	field.constraints.push_back("anch::val::minProperties(" + std::to_string(entry.minOccurs) + ")");
      }
      if(_options.constraints && entry.maxOccurs) {
	field.constraints.push_back("anch::val::maxProperties(" + std::to_string(*entry.maxOccurs) + ")");
      }
      return field;
      // Map -
    }
    if(const anch::xsd::Element* item = wrappedItem(*declaration, uri, field.uri) ; item != nullptr) {
      // Wrapped collection +
      field.wrapper = field.xml;
      field.xml = item->name;
      field.shape = Shape::VECTOR;
      field.itemOptional = item->nillable;
      value(field, *item, uri, owner + pascal(item->name), path + "/" + item->name, nullptr);
      field.initializer.clear();
      field.collapse = false;
      if(_options.constraints && item->minOccurs > 0) {
	field.constraints.push_back("anch::val::minItems(" + std::to_string(item->minOccurs) + ")");
      }
      if(_options.constraints && item->maxOccurs) {
	field.constraints.push_back("anch::val::maxItems(" + std::to_string(*item->maxOccurs) + ")");
      }
      return field;
      // Wrapped collection -
    }
  }
  // Single element +
  value(field, *declaration, declarationUri, hint, path, global ? &*global : nullptr);
  if(declaration->nillable || minOccurs == 0) {
    field.shape = Shape::OPTIONAL;
    field.initializer.clear();
  }
  const std::optional<std::string>& defaultValue = declaration->defaultValue;
  if(defaultValue) {
    std::optional<std::string> init;
    if(field.shape == Shape::VALUE && field.scalar) {
      init = initializer(*field.scalar, *defaultValue);
    }
    if(init) {
      field.initializer = *init;
    } else {
      warn(path, "default value '" + *defaultValue + "' is not generated");
    }
  }
  if(declaration->fixed) {
    warn(path, "fixed value is not checked");
  }
  return field;
  // Single element -
}

std::vector<std::string>
Generator::sort() {
  std::vector<std::string> order;
  std::set<std::string> done;
  std::set<std::string> stack;
  std::function<void(const std::string&)> visit = [&](const std::string& name) {
    if(done.contains(name)) {
      return;
    }
    stack.insert(name);
    for(Field& field : _models.at(name).fields) {
      if(field.model.empty()) {
	continue;
      }
      if(stack.contains(field.model)) {
	if(field.shape == Shape::VALUE || field.shape == Shape::OPTIONAL) {
	  field.shape = Shape::POINTER; // recursion: std::vector and std::map members accept incomplete types
	}
	continue;
      }
      visit(field.model);
    }
    stack.erase(name);
    done.insert(name);
    order.push_back(name);
  };
  for(const std::string& name : _modelOrder) {
    visit(name);
  }
  return order;
}



anch::xsd::GeneratedModels
anch::xsd::generateModels(const SchemaSet& schemas, const anch::xsd::ModelOptions& options) {
  return Generator(schemas, options).generate();
}

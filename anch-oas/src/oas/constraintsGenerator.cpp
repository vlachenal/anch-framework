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

#include <regex>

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


void
Generator::inconsistent(const std::optional<uint64_t>& min, const std::optional<uint64_t>& max,
			const std::string& minKeyword, const std::string& maxKeyword, const std::string& path) {
  if(min.has_value() && max.has_value() && min.value() > max.value()) {
    constraintWarning(path, minKeyword + " " + std::to_string(min.value()) + " is greater than " + maxKeyword + " "
		      + std::to_string(max.value()) + ": no value is valid");
  }
}

const Schema*
Generator::constrained(const Schema& schema) const {
  const Schema* current = &schema;
  for(std::size_t depth = 0 ; current->ref.has_value() ; ++depth) {
    if(depth > _api.components.schemas.size()) { // recursive aliases are not generated
      return nullptr;
    }
    std::string component = componentName(current->ref.value());
    const std::string& type = _componentTypes.at(component);
    if(_modelNames.contains(type) || _enums.contains(type)) {
      return nullptr;
    }
    current = &_api.components.schemas.at(component);
  }
  return current;
}

void
Generator::valueConstraints(const Schema* schema, const Type& type, const std::string& path, Constraints& res) {
  if(schema == nullptr || type.model || type.enumeration) {
    return;
  }
  const std::string& cpp = type.cpp;
  bool string = (cpp == "std::string");
  bool formatted = (cpp == "anch::UUID" || cpp == "anch::date::DateTime" || cpp == "anch::date::Date");
  bool integer = (cpp == "int32_t" || cpp == "int64_t");
  bool number = integer || cpp == "float" || cpp == "double";
  auto ignored = [&](const std::string& keyword) {
    constraintWarning(path, keyword + " is ignored for " + cpp + " value");
  };
  // Strings +
  auto length = [&](const std::optional<uint64_t>& value, const std::string& keyword) {
    if(!value.has_value()) {
      return;
    }
    if(string) {
      res.code.push_back("anch::val::" + keyword + "(" + std::to_string(value.value()) + ")");
      res.doc.push_back(keyword + " " + std::to_string(value.value()));
      res.checks.push_back(Check{keyword, std::to_string(value.value()), {}});
    } else if(!formatted) { // formatted strings are checked by their own parser
      ignored(keyword);
    }
  };
  length(schema->minLength, "minLength");
  length(schema->maxLength, "maxLength");
  if(string) {
    inconsistent(schema->minLength, schema->maxLength, "minLength", "maxLength", path);
  }
  if(schema->pattern.has_value() && string) {
    const std::string& pattern = schema->pattern.value();
    try { // pattern is checked here: an invalid pattern would raise an error when mapper is registered
      std::regex check(pattern, std::regex::ECMAScript);
      res.code.push_back("anch::val::pattern(" + literal(pattern) + ")");
      res.doc.push_back("pattern " + pattern);
      res.checks.push_back(Check{"pattern", pattern, {}});
    } catch(const std::regex_error& error) {
      constraintWarning(path, "pattern " + pattern + " is not a valid ECMAScript regular expression (" + error.what() + "): ignored");
    }
  }
  if(schema->format.has_value() && string) { // unknown formats are not checked by anch-json
    res.code.push_back("anch::val::format(" + literal(schema->format.value()) + ")");
    res.checks.push_back(Check{"format", schema->format.value(), {}});
  }
  // Strings -
  // Numbers +
  auto bound = [&](const std::optional<Scalar>& value, bool exclusive, const std::string& keyword, const std::string& exclusiveKeyword) {
    if(!value.has_value()) {
      return;
    }
    if(!number) {
      ignored(keyword);
      return;
    }
    if(value->kind != Scalar::Kind::NUMBER) {
      constraintWarning(path, keyword + " is not a number: ignored");
      return;
    }
    if(!representable(value->text)) {
      constraintWarning(path, keyword + " " + value->text + " is outside double range: ignored");
      return;
    }
    if(integer && !inRange(value->text, cpp)) {
      constraintWarning(path, keyword + " " + value->text + " is outside " + cpp + " range");
    }
    const std::string& name = exclusive ? exclusiveKeyword : keyword;
    res.code.push_back("anch::val::" + name + "(" + numberLiteral(value->text) + ")");
    res.doc.push_back(name + " " + value->text);
    res.checks.push_back(Check{name, value->text, {}});
  };
  bound(schema->minimum, schema->exclusiveMinimum.value_or(false), "minimum", "exclusiveMinimum");
  bound(schema->maximum, schema->exclusiveMaximum.value_or(false), "maximum", "exclusiveMaximum");
  if(number && schema->minimum.has_value() && schema->maximum.has_value()
     && schema->minimum->kind == Scalar::Kind::NUMBER && schema->maximum->kind == Scalar::Kind::NUMBER
     && representable(schema->minimum->text) && representable(schema->maximum->text)) { // ignored bounds are not compared
    long double min = numberValue(schema->minimum->text);
    long double max = numberValue(schema->maximum->text);
    bool exclusive = schema->exclusiveMinimum.value_or(false) || schema->exclusiveMaximum.value_or(false);
    if(min > max || (exclusive && min == max)) {
      constraintWarning(path, "minimum " + schema->minimum->text + " and maximum " + schema->maximum->text
			+ " are inconsistent: no value is valid");
    }
  }
  if(schema->multipleOf.has_value()) {
    const Scalar& divisor = schema->multipleOf.value();
    if(!number) {
      ignored("multipleOf");
    } else if(divisor.kind != Scalar::Kind::NUMBER || !(numberValue(divisor.text) > 0.0L) || !representable(divisor.text)) {
      constraintWarning(path, "multipleOf has to be a strictly positive number: ignored");
    } else {
      res.code.push_back("anch::val::multipleOf(" + numberLiteral(divisor.text) + ")");
      res.doc.push_back("multipleOf " + divisor.text);
      res.checks.push_back(Check{"multipleOf", divisor.text, {}});
    }
  }
  // Numbers -
  // Enumeration (string enumerations are generated as enum class) +
  if(!schema->enumeration.empty()) {
    std::vector<std::string> values;
    std::vector<std::string> texts;
    for(const Scalar& value : schema->enumeration) {
      if(value.kind == Scalar::Kind::NUL) { // null is allowed by nullable
	continue;
      }
      bool valid = false;
      if(number) {
	valid = (value.kind == Scalar::Kind::NUMBER) && representable(value.text)
	  && (!integer || (isIntegerText(value.text) && inRange(value.text, cpp)));
      } else if(cpp == "bool") {
	valid = (value.kind == Scalar::Kind::BOOLEAN);
      } else if(string) {
	valid = (value.kind == Scalar::Kind::STRING);
      }
      if(!valid) {
	constraintWarning(path, "enum value " + (value.kind == Scalar::Kind::STRING ? literal(value.text) : value.text) + " is not a "
	     + cpp + " value: enum is not checked");
	values.clear();
	break;
      }
      values.push_back(value.kind == Scalar::Kind::STRING ? literal(value.text) : (number ? numberLiteral(value.text) : value.text));
      texts.push_back(value.text);
    }
    if(!values.empty()) {
      res.code.push_back("anch::val::allowed<" + cpp + ">({" + join(values, ", ") + "})");
      res.checks.push_back(Check{"allowed", {}, std::move(texts)});
    }
  }
  // Enumeration -
}

const Constraints&
Generator::propertyConstraints(const Schema& property, const Type& type, const std::string& path) {
  auto found = _constraints.find(&property);
  if(found != _constraints.end()) {
    return found->second;
  }
  Constraints res;
  const Schema* schema = _options.constraints ? constrained(property) : nullptr;
  if(schema == nullptr) {
    return _constraints[&property] = res;
  }
  auto size = [&](const std::optional<uint64_t>& value, const std::string& keyword) {
    if(value.has_value()) {
      res.code.push_back("anch::val::" + keyword + "(" + std::to_string(value.value()) + ")");
      res.doc.push_back(keyword + " " + std::to_string(value.value()));
      res.checks.push_back(Check{keyword, std::to_string(value.value()), {}});
    }
  };
  const Schema* items = nullptr;
  switch(type.container) {
  case Container::VECTOR:
    size(schema->minItems, "minItems");
    size(schema->maxItems, "maxItems");
    inconsistent(schema->minItems, schema->maxItems, "minItems", "maxItems", path);
    if(schema->uniqueItems.value_or(false)) {
      if(type.cpp == "bool") { // std::vector<bool> items are not references
	constraintWarning(path, "uniqueItems is not supported for boolean arrays: ignored");
      } else {
	res.code.push_back("anch::val::uniqueItems");
	res.doc.push_back("uniqueItems");
	res.checks.push_back(Check{"uniqueItems", {}, {}});
      }
    }
    items = schema->items ? constrained(*schema->items) : nullptr;
    break;
  case Container::MAP:
    size(schema->minProperties, "minProperties");
    size(schema->maxProperties, "maxProperties");
    inconsistent(schema->minProperties, schema->maxProperties, "minProperties", "maxProperties", path);
    items = (schema->additionalProperties.has_value() && schema->additionalProperties->schema)
      ? constrained(*schema->additionalProperties->schema) : nullptr;
    break;
  case Container::NONE:
    valueConstraints(schema, type, path, res);
    break;
  }
  if(type.container != Container::NONE) {
    Constraints itemsConstraints;
    valueConstraints(items, type, path + (type.container == Container::VECTOR ? "[]" : "{}"), itemsConstraints);
    if(!itemsConstraints.code.empty()) {
      res.code.push_back("anch::val::items(" + join(itemsConstraints.code, ", ") + ")");
      res.items = std::move(itemsConstraints.checks);
    }
    if(!itemsConstraints.doc.empty()) {
      res.doc.push_back("items: " + join(itemsConstraints.doc, ", "));
    }
  }
  return _constraints[&property] = res;
}

std::vector<std::string>
Generator::xmlOptions(const std::string& json, const Schema& property, Field& field, const std::string& path) {
  std::vector<std::string> res;
  field.xmlName = json;
  if(!_xml) {
    return res;
  }
  const Type& type = field.type;
  const XmlObject* xml = property.xml.has_value() ? &property.xml.value() : nullptr;
  const bool array = type.container == Container::VECTOR;
  const bool map = type.container == Container::MAP;
  std::string name = json;
  std::optional<std::string> uri = (xml == nullptr) ? std::nullopt : xml->uri;
  bool prefix = xml != nullptr && xml->prefix.has_value();
  if(xml != nullptr && xml->attribute.value_or(false)) {
    if(array || map || type.model) {
      constraintWarning(path, "xml attribute is ignored for arrays, maps and objects (XML attributes are scalars)");
    } else {
      res.push_back("anch::xml::attribute");
      field.xmlAttribute = true;
    }
  }
  if(array) {
    // Items named by the xml object of the items (the property name by default), wrapper named by the xml object
    // of the array
    const XmlObject* items = (property.items && property.items->xml.has_value()) ? &property.items->xml.value()
      : nullptr;
    if(items != nullptr) {
      name = items->name.value_or(name);
      prefix = prefix || items->prefix.has_value();
      if(items->uri.has_value()) {
	if(!uri.has_value()) {
	  uri = items->uri;
	} else if(uri != items->uri) {
	  constraintWarning(path, "xml namespace of the items is ignored (the array has another one)");
	}
      }
    }
    if(xml != nullptr && xml->wrapped.value_or(false)) {
      res.push_back("anch::xml::wrapped(" + literal(xml->name.value_or(json)) + ")");
      field.xmlWrapper = xml->name.value_or(json);
    }
  } else {
    if(xml != nullptr && xml->name.has_value()) {
      name = xml->name.value();
    }
    if(xml != nullptr && xml->wrapped.value_or(false)) {
      constraintWarning(path, "xml wrapped is ignored for values which are not arrays");
    }
    if(map) {
      _warnings.push_back(path + ": map is written in XML as entry elements with key and value elements");
    }
  }
  if(prefix) {
    _warnings.push_back(path + ": xml prefix is ignored (anch-xml chooses the prefixes)");
  }
  if(name != json) {
    res.push_back("anch::xml::name(" + literal(name) + ")");
  }
  field.xmlName = name;
  if(uri.has_value()) {
    res.push_back("anch::xml::ns(" + literal(uri.value()) + ")");
  }
  field.xmlNs = uri;
  return res;
}

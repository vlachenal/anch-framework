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
#include "oas/detail/generator.hpp"

#ifdef ANCH_OAS_XSD
#include <format>
#include <stdexcept>

#include "xsd/generator.hpp"
#endif

using anch::oas::GeneratedModels;
using anch::oas::GeneratorError;
using anch::oas::detail::Check;
using anch::oas::detail::Container;
using anch::oas::detail::Field;
using anch::oas::detail::Generator;
using anch::oas::detail::Model;
using anch::oas::detail::Type;

#ifdef ANCH_OAS_XSD
namespace {

  /*!
   * Call a function with a JSON number of the type of its C++ literal ( \ref anch::oas::detail::numberLiteral ):
   * the facets and the notes are the ones of the constraints of the generated models
   *
   * \param text the JSON number
   * \param function the function
   */
  template<typename F>
  void
  withNumber(const std::string& text, F&& function) {
    const char* end = text.data() + text.size();
    if(anch::oas::detail::isIntegerText(text)) {
      int64_t signedValue = 0;
      if(auto res = std::from_chars(text.data(), end, signedValue) ; res.ec == std::errc() && res.ptr == end) {
	function(signedValue);
	return;
      }
      uint64_t unsignedValue = 0;
      if(auto res = std::from_chars(text.data(), end, unsignedValue) ; res.ec == std::errc() && res.ptr == end) {
	function(unsignedValue);
	return;
      }
    }
    double value = 0.0;
    std::from_chars(text.data(), end, value);
    function(value);
  }

  /*!
   * Lexical form of an allowed value converted to the C++ type ( \c anch::val::allowed<T> )
   *
   * \param text the JSON value
   * \param cpp the C++ type
   *
   * \return the lexical form
   */
  std::string
  lexical(const std::string& text, const std::string& cpp) {
    const char* end = text.data() + text.size();
    if(cpp == "int32_t") {
      int32_t value = 0;
      std::from_chars(text.data(), end, value);
      return anch::xml::detail::format(value);
    }
    if(cpp == "int64_t") {
      int64_t value = 0;
      std::from_chars(text.data(), end, value);
      return anch::xml::detail::format(value);
    }
    if(cpp == "float") {
      float value = 0.0F;
      std::from_chars(text.data(), end, value);
      return anch::xml::detail::format(value);
    }
    if(cpp == "double") {
      double value = 0.0;
      std::from_chars(text.data(), end, value);
      return anch::xml::detail::format(value);
    }
    return text;
  }

  /*!
   * Apply a constraint to a scalar description
   *
   * \param simple the scalar description
   * \param check the constraint
   * \param cpp the C++ type
   */
  void
  apply(anch::xsd::SimpleDescription& simple, const Check& check, const std::string& cpp) {
    const std::string& keyword = check.keyword;
    if(keyword == "minLength" || keyword == "maxLength") {
      std::size_t value = 0;
      std::from_chars(check.value.data(), check.value.data() + check.value.size(), value);
      (keyword == "minLength") ? simple.minLength(value) : simple.maxLength(value);
    } else if(keyword == "pattern") {
      simple.pattern(check.value, false);
    } else if(keyword == "format") {
      simple.format(check.value);
    } else if(keyword == "minimum" || keyword == "exclusiveMinimum") {
      withNumber(check.value, [&](auto value) { simple.minimum(value, keyword == "exclusiveMinimum"); });
    } else if(keyword == "maximum" || keyword == "exclusiveMaximum") {
      withNumber(check.value, [&](auto value) { simple.maximum(value, keyword == "exclusiveMaximum"); });
    } else if(keyword == "multipleOf") {
      withNumber(check.value, [&](auto value) { simple.note("multipleOf " + std::format("{}", value)); });
    } else if(keyword == "allowed") {
      std::vector<std::string> values;
      for(const std::string& value : check.values) {
	values.push_back(lexical(value, cpp));
      }
      simple.allowed(std::move(values));
    } else {
      simple.note(check.value.empty() ? keyword : keyword + " " + check.value);
    }
  }

}

void
Generator::generateSchemas(const std::vector<std::string>& order, GeneratedModels& res) {
  // Scalar: built-in type of the C++ type (as anch::xsd::describe does) and constraints +
  auto simpleOf = [this](const Type& type, const std::vector<Check>& checks) {
    anch::xsd::SimpleDescription simple;
    const std::string& cpp = type.cpp;
    if(type.enumeration) {
      simple.builtin = "token";
      for(const auto& [value, identifier] : _enums.at(cpp).values) {
	simple.facets.enumeration.push_back(value);
      }
    } else if(cpp == "bool") {
      simple.builtin = "boolean";
      simple.kind = anch::xsd::SimpleKind::BOOLEAN;
    } else if(cpp == "int32_t" || cpp == "int64_t") {
      simple.builtin = (cpp == "int32_t") ? "int" : "long";
      simple.kind = anch::xsd::SimpleKind::DECIMAL;
    } else if(cpp == "float" || cpp == "double") {
      simple.builtin = cpp;
      simple.kind = anch::xsd::SimpleKind::FLOAT;
    } else if(cpp == "anch::UUID") {
      simple.addPattern(std::string(anch::xsd::detail::UUID_PATTERN));
    } else if(cpp == "anch::date::DateTime") {
      simple.builtin = "dateTime";
      simple.kind = anch::xsd::SimpleKind::DATE;
      simple.addPattern(std::string(anch::xsd::detail::DATE_PATTERN) + "T" + std::string(anch::xsd::detail::TIME_PATTERN)
			+ std::string(anch::xsd::detail::OFFSET_PATTERN));
    } else if(cpp == "anch::date::Date") {
      simple.builtin = "date";
      simple.kind = anch::xsd::SimpleKind::DATE;
      simple.addPattern(std::string(anch::xsd::detail::DATE_PATTERN));
    } else if(cpp == "anch::date::OffsetTime") {
      simple.builtin = "time";
      simple.kind = anch::xsd::SimpleKind::DATE;
      simple.addPattern(std::string(anch::xsd::detail::TIME_PATTERN) + std::string(anch::xsd::detail::OFFSET_PATTERN));
    }
    for(const Check& check : checks) {
      apply(simple, check, cpp);
    }
    return simple;
  };
  auto valueOf = [&simpleOf](const Type& type, const std::vector<Check>& checks) {
    anch::xsd::ValueDescription value;
    if(type.model) {
      value.kind = anch::xsd::ValueKind::OBJECT;
      value.object = type.cpp;
    } else {
      value.simple = simpleOf(type, checks);
    }
    return value;
  };
  // Scalar: built-in type of the C++ type (as anch::xsd::describe does) and constraints -
  anch::xsd::Descriptions descriptions;
  for(const std::string& name : order) {
    const Model& model = _models.at(name);
    anch::xsd::ObjectDescription& object = descriptions.objects[name];
    object.element = anch::xsd::ElementDescription{model.element, model.elementNs.value_or(std::string())};
    for(const Field& field : model.fields) {
      if(field.part) {
	continue;
      }
      anch::xsd::FieldDescription description;
      description.name = field.xmlName.empty() ? field.json : field.xmlName;
      description.ns = field.xmlNs;
      description.required = field.required;
      switch(field.type.container) {
      case Container::VECTOR:
	description.collection = true;
	description.wrapper = field.xmlWrapper;
	for(const Check& check : field.checks) {
	  std::size_t value = 0;
	  std::from_chars(check.value.data(), check.value.data() + check.value.size(), value);
	  if(check.keyword == "minItems") {
	    description.minItems = value;
	  } else if(check.keyword == "maxItems") {
	    description.maxItems = value;
	  } else {
	    description.notes.push_back(check.value.empty() ? check.keyword : check.keyword + " " + check.value);
	  }
	}
	description.value = valueOf(field.type, field.itemsChecks);
	break;
      case Container::MAP:
	description.value.kind = anch::xsd::ValueKind::MAP;
	for(const Check& check : field.checks) {
	  std::size_t value = 0;
	  std::from_chars(check.value.data(), check.value.data() + check.value.size(), value);
	  if(check.keyword == "minProperties") {
	    description.value.minEntries = value;
	  } else if(check.keyword == "maxProperties") {
	    description.value.maxEntries = value;
	  } else {
	    description.value.notes.push_back(check.value.empty() ? check.keyword : check.keyword + " " + check.value);
	  }
	}
	description.value.entries = std::make_shared<anch::xsd::ValueDescription>(valueOf(field.type,
											    field.itemsChecks));
	break;
      case Container::NONE:
	description.kind = field.xmlAttribute ? anch::xsd::FieldKind::ATTRIBUTE : anch::xsd::FieldKind::ELEMENT;
	description.value = valueOf(field.type, field.checks);
	description.value.nillable = field.optional || field.pointer;
	break;
      }
      object.fields.push_back(std::move(description));
    }
    descriptions.roots.push_back(name);
  }
  // Schemas: one by namespace +
  anch::xsd::GenerationOptions options;
  options.location = [this](std::string_view uri) {
    return uri.empty() ? _options.name + ".xsd" : anch::xsd::defaultLocation(uri);
  };
  anch::xsd::Generated generated;
  try {
    generated = anch::xsd::generate(descriptions, options);
  } catch(const std::logic_error& error) {
    throw GeneratorError(std::string("XML schemas: ") + error.what());
  }
  anch::xml::MappingOptions writing;
  writing.prettify_nbs = 2;
  for(const auto& [uri, schema] : generated.schemas.schemas()) {
    res.schemas.push_back(anch::oas::GeneratedSchema{uri, schema.location, anch::xsd::write(schema, writing)});
  }
  _warnings.insert(_warnings.end(), generated.warnings.begin(), generated.warnings.end());
  // Schemas: one by namespace -
}

#else
void
Generator::generateSchemas(const std::vector<std::string>&, GeneratedModels&) {
  throw GeneratorError("XML schemas generation needs anch-oas built with anch-xsd (ANCH_BUILD_XSD)");
}
#endif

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
#include "xml/xsd/generator.hpp"

using anch::xml::xsd::Attribute;
using anch::xml::xsd::Element;
using anch::xml::xsd::QName;
using anch::xml::xsd::Schema;
using anch::xml::xsd::SimpleType;
using anch::xml::xsd::TypeRef;
using anch::xml::xsd::detail::GeneratorState;
using anch::xml::xsd::detail::SimpleBuilder;

std::string
anch::xml::xsd::defaultLocation(std::string_view uri) {
  if(uri.empty()) {
    return "schema.xsd";
  }
  std::string location;
  for(const char c : uri) {
    const bool valid = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-';
    location += valid ? c : '_';
  }
  return location + ".xsd";
}

// SimpleBuilder +
void
SimpleBuilder::pattern(const std::string& pattern) {
  if(facets.patterns.empty()) {
    facets.patterns.push_back(pattern);
  } else {
    patterns.push_back(pattern);
  }
}

TypeRef
SimpleBuilder::build() const {
  TypeRef type;
  type.name = QName{std::string(anch::xml::xsd::XS_URI), builtin};
  if(!facets.empty()) {
    auto restriction = std::make_shared<SimpleType>();
    restriction->base = std::move(type);
    restriction->facets = facets;
    type = TypeRef();
    type.simple = std::move(restriction);
  }
  for(const std::string& pattern : patterns) {
    auto restriction = std::make_shared<SimpleType>();
    restriction->base = std::move(type);
    restriction->facets.patterns.push_back(pattern);
    type = TypeRef();
    type.simple = std::move(restriction);
  }
  return type;
}
// SimpleBuilder -

// GeneratorState +
anch::xml::xsd::Generated&
GeneratorState::generated() noexcept {
  return _generated;
}

void
GeneratorState::addImport(const std::string& from, const std::string& uri) {
  _generated.schemas.schema(uri);
  if(from == uri) {
    return;
  }
  Schema& schema = _generated.schemas.schema(from);
  for(const anch::xml::xsd::Import& import : schema.imports) {
    if(import.uri == uri) {
      return;
    }
  }
  schema.imports.push_back(anch::xml::xsd::Import{uri, {}});
}

void
GeneratorState::addElement(const std::string& uri, const Element& element) {
  Schema& schema = _generated.schemas.schema(uri);
  for(const Element& declared : schema.elements) {
    if(declared.name == element.name) {
      if(!(declared == element)) {
	throw std::logic_error("XML element '" + element.name + "' of namespace '" + uri
			       + "' is declared twice differently");
      }
      return;
    }
  }
  schema.elements.push_back(element);
}

void
GeneratorState::addAttribute(const std::string& uri, const Attribute& attribute) {
  Schema& schema = _generated.schemas.schema(uri);
  for(const Attribute& declared : schema.attributes) {
    if(declared.name == attribute.name) {
      if(!(declared == attribute)) {
	throw std::logic_error("XML attribute '" + attribute.name + "' of namespace '" + uri
			       + "' is declared twice differently");
      }
      return;
    }
  }
  schema.attributes.push_back(attribute);
}

QName
GeneratorState::nameSimpleType(const TypeRef& type, const std::string& uri, const std::string& name) {
  if(!type.name.empty()) {
    return type.name;
  }
  Schema& schema = _generated.schemas.schema(uri);
  SimpleType named = *type.simple;
  for(std::size_t index = 1 ; ; ++index) {
    named.name = (index == 1) ? name : name + std::to_string(index);
    bool used = false;
    for(const SimpleType& declared : schema.simpleTypes) {
      if(declared.name == named.name) {
	if(declared == named) {
	  return QName{uri, named.name};
	}
	used = true;
      }
    }
    for(const anch::xml::xsd::ComplexType& declared : schema.complexTypes) {
      used = used || declared.name == named.name;
    }
    if(!used) {
      break;
    }
  }
  schema.simpleTypes.push_back(named);
  return QName{uri, named.name};
}

std::string
GeneratorState::warn(const std::string& path, const std::vector<std::string>& notes) {
  std::string documentation;
  for(const std::string& note : notes) {
    _generated.warnings.push_back(path + ": " + note + " is not expressed by the schema");
    documentation += (documentation.empty() ? "" : "\n") + note;
  }
  return documentation;
}

void
GeneratorState::locate(const anch::xml::xsd::GenerationOptions& options) {
  const auto location = [&options](std::string_view uri) {
    return options.location ? options.location(uri) : anch::xml::xsd::defaultLocation(uri);
  };
  std::vector<std::string> uris;
  for(const auto& [uri, schema] : _generated.schemas.schemas()) {
    uris.push_back(uri);
  }
  for(const std::string& uri : uris) {
    Schema& schema = _generated.schemas.schema(uri);
    schema.location = location(uri);
    for(anch::xml::xsd::Import& import : schema.imports) {
      import.location = location(import.uri);
    }
  }
}
// GeneratorState -

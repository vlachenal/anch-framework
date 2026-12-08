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
#include "xml/xsd/schema.hpp"

#include <sstream>
#include <utility>

#include "xml/writerContext.hpp"

using anch::xml::WriterContext;
using anch::xml::xsd::Attribute;
using anch::xml::xsd::ComplexType;
using anch::xml::xsd::Element;
using anch::xml::xsd::Facets;
using anch::xml::xsd::QName;
using anch::xml::xsd::Schema;
using anch::xml::xsd::SchemaError;
using anch::xml::xsd::SchemaSet;
using anch::xml::xsd::SimpleType;
using anch::xml::xsd::TypeRef;
using anch::xml::xsd::WhiteSpace;

// Model +
bool
Facets::empty() const noexcept {
  return !length && !minLength && !maxLength && patterns.empty() && enumeration.empty() && !minInclusive
    && !maxInclusive && !minExclusive && !maxExclusive && !totalDigits && !fractionDigits && !whiteSpace;
}

bool
TypeRef::empty() const noexcept {
  return name.empty() && !simple && !complex;
}

bool
TypeRef::operator==(const TypeRef& other) const {
  if(name != other.name || static_cast<bool>(simple) != static_cast<bool>(other.simple)
     || static_cast<bool>(complex) != static_cast<bool>(other.complex)) {
    return false;
  }
  return (!simple || *simple == *other.simple) && (!complex || *complex == *other.complex);
}

Schema&
SchemaSet::schema(std::string_view uri) {
  auto iter = _schemas.find(uri);
  if(iter == _schemas.end()) {
    iter = _schemas.emplace(std::string(uri), Schema()).first;
    iter->second.targetNamespace = std::string(uri);
  }
  return iter->second;
}

const Schema*
SchemaSet::find(std::string_view uri) const noexcept {
  auto iter = _schemas.find(uri);
  return (iter == _schemas.end()) ? nullptr : &iter->second;
}

const std::map<std::string, Schema, std::less<>>&
SchemaSet::schemas() const noexcept {
  return _schemas;
}

namespace {

  template<typename C, typename V>
  const C*
  findNamed(const SchemaSet& set, const QName& name, V Schema::* components) {
    const Schema* schema = set.find(name.uri);
    if(schema == nullptr) {
      return nullptr;
    }
    for(const C& component : schema->*components) {
      if(component.name == name.local) {
	return &component;
      }
    }
    return nullptr;
  }

}

const Element*
SchemaSet::element(const QName& name) const noexcept {
  return findNamed<Element>(*this, name, &Schema::elements);
}

const Attribute*
SchemaSet::attribute(const QName& name) const noexcept {
  return findNamed<Attribute>(*this, name, &Schema::attributes);
}

const ComplexType*
SchemaSet::complexType(const QName& name) const noexcept {
  return findNamed<ComplexType>(*this, name, &Schema::complexTypes);
}

const SimpleType*
SchemaSet::simpleType(const QName& name) const noexcept {
  return findNamed<SimpleType>(*this, name, &Schema::simpleTypes);
}

SchemaError::SchemaError(const std::string& path, const std::string& message):
  std::runtime_error(path.empty() ? message : path + ": " + message), _path(path) {
  // Nothing to do
}

const std::string&
SchemaError::getPath() const noexcept {
  return _path;
}
// Model -

// Writer +
namespace {

  /*! Schema document writer: prefixes of the namespaces */
  class SchemaWriter {
  private:
    WriterContext& _writer;
    const Schema& _schema;
    std::vector<std::pair<std::string, std::string>> _prefixes; // uri, prefix

  public:
    SchemaWriter(WriterContext& writer, const Schema& schema): _writer(writer), _schema(schema) {
      _prefixes.emplace_back(std::string(anch::xml::xsd::XS_URI), "xs");
      if(!schema.targetNamespace.empty()) {
	_prefixes.emplace_back(schema.targetNamespace, "tns");
      }
      std::size_t index = 0;
      for(const anch::xml::xsd::Import& import : schema.imports) {
	if(!import.uri.empty() && prefix(import.uri) == nullptr) {
	  _prefixes.emplace_back(import.uri, "ns" + std::to_string(++index));
	}
      }
    }

    void
    write() {
      _writer.startElement("xs:schema");
      for(const auto& [uri, prefix] : _prefixes) {
	_writer.namespaceDeclaration(prefix, uri);
      }
      if(!_schema.targetNamespace.empty()) {
	_writer.attribute("targetNamespace", _schema.targetNamespace);
      }
      _writer.attribute("elementFormDefault", "qualified");
      _writer.attribute("attributeFormDefault", "unqualified");
      documentation(_schema.documentation);
      for(const anch::xml::xsd::Import& import : _schema.imports) {
	_writer.startElement("xs:import");
	if(!import.uri.empty()) {
	  _writer.attribute("namespace", import.uri);
	}
	if(!import.location.empty()) {
	  _writer.attribute("schemaLocation", import.location);
	}
	_writer.endElement();
      }
      for(const Element& element : _schema.elements) {
	writeElement(element, true);
      }
      for(const Attribute& attribute : _schema.attributes) {
	writeAttribute(attribute, true);
      }
      for(const ComplexType& type : _schema.complexTypes) {
	writeComplexType(type);
      }
      for(const SimpleType& type : _schema.simpleTypes) {
	writeSimpleType(type);
      }
      _writer.endElement();
      _writer.end();
    }

  private:
    const std::string*
    prefix(std::string_view uri) const noexcept {
      for(const auto& [known, prefix] : _prefixes) {
	if(known == uri) {
	  return &prefix;
	}
      }
      return nullptr;
    }

    std::string
    qualified(const QName& name) const {
      if(name.uri.empty()) {
	return name.local;
      }
      const std::string* found = prefix(name.uri);
      if(found == nullptr) {
	throw SchemaError(_schema.location, "namespace '" + name.uri + "' of '" + name.local + "' is not imported");
      }
      return *found + ':' + name.local;
    }

    void
    documentation(const std::string& text) {
      if(text.empty()) {
	return;
      }
      _writer.startElement("xs:annotation");
      _writer.startElement("xs:documentation");
      _writer.text(text);
      _writer.endElement();
      _writer.endElement();
    }

    /*! Type attribute of a named type */
    void
    typeAttribute(std::string_view attribute, const TypeRef& type) {
      if(!type.name.empty()) {
	_writer.attribute(attribute, qualified(type.name));
      }
    }

    /*! Anonymous type definition */
    void
    anonymous(const TypeRef& type) {
      if(type.simple) {
	writeSimpleType(*type.simple);
      } else if(type.complex) {
	writeComplexType(*type.complex);
      }
    }

    static std::string
    occurs(std::size_t value) {
      return std::to_string(value);
    }

    void
    writeElement(const Element& element, bool global) {
      _writer.startElement("xs:element");
      if(element.ref.empty()) {
	_writer.attribute("name", element.name);
	typeAttribute("type", element.type);
      } else {
	_writer.attribute("ref", qualified(element.ref));
      }
      if(!global) {
	if(element.minOccurs != 1) {
	  _writer.attribute("minOccurs", occurs(element.minOccurs));
	}
	if(!element.maxOccurs) {
	  _writer.attribute("maxOccurs", "unbounded");
	} else if(*element.maxOccurs != 1) {
	  _writer.attribute("maxOccurs", occurs(*element.maxOccurs));
	}
	if(element.ref.empty() && !element.qualified) {
	  _writer.attribute("form", "unqualified");
	}
      }
      if(element.nillable) {
	_writer.attribute("nillable", "true");
      }
      if(element.defaultValue) {
	_writer.attribute("default", *element.defaultValue);
      }
      if(element.fixed) {
	_writer.attribute("fixed", *element.fixed);
      }
      documentation(element.documentation);
      anonymous(element.type);
      _writer.endElement();
    }

    void
    writeAttribute(const Attribute& attribute, bool global) {
      _writer.startElement("xs:attribute");
      if(attribute.ref.empty()) {
	_writer.attribute("name", attribute.name);
	typeAttribute("type", attribute.type);
      } else {
	_writer.attribute("ref", qualified(attribute.ref));
      }
      if(!global) {
	if(attribute.required) {
	  _writer.attribute("use", "required");
	}
	if(attribute.ref.empty() && attribute.qualified) {
	  _writer.attribute("form", "qualified");
	}
      }
      if(attribute.defaultValue) {
	_writer.attribute("default", *attribute.defaultValue);
      }
      if(attribute.fixed) {
	_writer.attribute("fixed", *attribute.fixed);
      }
      documentation(attribute.documentation);
      anonymous(attribute.type);
      _writer.endElement();
    }

    void
    facet(std::string_view name, std::string_view value) {
      _writer.startElement(name);
      _writer.attribute("value", value);
      _writer.endElement();
    }

    void
    writeFacets(const Facets& facets) {
      if(facets.length) {
	facet("xs:length", std::to_string(*facets.length));
      }
      if(facets.minLength) {
	facet("xs:minLength", std::to_string(*facets.minLength));
      }
      if(facets.maxLength) {
	facet("xs:maxLength", std::to_string(*facets.maxLength));
      }
      for(const std::string& pattern : facets.patterns) {
	facet("xs:pattern", pattern);
      }
      for(const std::string& value : facets.enumeration) {
	facet("xs:enumeration", value);
      }
      if(facets.whiteSpace) {
	facet("xs:whiteSpace", *facets.whiteSpace == WhiteSpace::PRESERVE ? "preserve"
	      : (*facets.whiteSpace == WhiteSpace::REPLACE ? "replace" : "collapse"));
      }
      if(facets.minInclusive) {
	facet("xs:minInclusive", *facets.minInclusive);
      }
      if(facets.minExclusive) {
	facet("xs:minExclusive", *facets.minExclusive);
      }
      if(facets.maxInclusive) {
	facet("xs:maxInclusive", *facets.maxInclusive);
      }
      if(facets.maxExclusive) {
	facet("xs:maxExclusive", *facets.maxExclusive);
      }
      if(facets.totalDigits) {
	facet("xs:totalDigits", std::to_string(*facets.totalDigits));
      }
      if(facets.fractionDigits) {
	facet("xs:fractionDigits", std::to_string(*facets.fractionDigits));
      }
    }

    void
    writeList(const TypeRef& item) {
      _writer.startElement("xs:list");
      typeAttribute("itemType", item);
      anonymous(item);
      _writer.endElement();
    }

    void
    writeSimpleType(const SimpleType& type) {
      _writer.startElement("xs:simpleType");
      if(!type.name.empty()) {
	_writer.attribute("name", type.name);
      }
      documentation(type.documentation);
      if(type.list && type.facets.empty()) {
	writeList(type.base);
      } else {
	_writer.startElement("xs:restriction");
	if(type.list) {
	  _writer.startElement("xs:simpleType");
	  writeList(type.base);
	  _writer.endElement();
	} else {
	  typeAttribute("base", type.base);
	  anonymous(type.base);
	}
	writeFacets(type.facets);
	_writer.endElement();
      }
      _writer.endElement();
    }

    void
    writeComplexType(const ComplexType& type) {
      _writer.startElement("xs:complexType");
      if(!type.name.empty()) {
	_writer.attribute("name", type.name);
      }
      documentation(type.documentation);
      if(type.simpleContent) {
	_writer.startElement("xs:simpleContent");
	_writer.startElement("xs:extension");
	_writer.attribute("base", qualified(type.base));
	for(const Attribute& attribute : type.attributes) {
	  writeAttribute(attribute, false);
	}
	_writer.endElement();
	_writer.endElement();
      } else {
	if(!type.base.empty()) {
	  _writer.startElement("xs:complexContent");
	  _writer.startElement("xs:extension");
	  _writer.attribute("base", qualified(type.base));
	}
	if(!type.sequence.empty()) {
	  _writer.startElement("xs:sequence");
	  for(const Element& element : type.sequence) {
	    writeElement(element, false);
	  }
	  _writer.endElement();
	}
	for(const Attribute& attribute : type.attributes) {
	  writeAttribute(attribute, false);
	}
	if(!type.base.empty()) {
	  _writer.endElement();
	  _writer.endElement();
	}
      }
      _writer.endElement();
    }

  };

}

void
anch::xml::xsd::write(const Schema& schema, std::ostream& out, const anch::xml::MappingOptions& options) {
  WriterContext writer(out, options);
  if(options.serialize_declaration) {
    writer.declaration();
  }
  SchemaWriter(writer, schema).write();
}

std::string
anch::xml::xsd::write(const Schema& schema, const anch::xml::MappingOptions& options) {
  std::ostringstream out;
  anch::xml::xsd::write(schema, out, options);
  return out.str();
}
// Writer -

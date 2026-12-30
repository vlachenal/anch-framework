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
#include "xsd/validator.hpp"

#include <sstream>

#include "xsd/detail/compiled.hpp"
#include "xml/mappingError.hpp"
#include "xml/readerContext.hpp"

using anch::xml::ErrorCode;
using anch::xml::MappingError;
using anch::xml::ReaderContext;
using anch::xsd::QName;
using anch::xsd::SchemaSet;
using anch::xsd::WhiteSpace;
using anch::xsd::detail::AttributeDecl;
using anch::xsd::detail::Compiled;
using anch::xsd::detail::Complex;
using anch::xsd::detail::ElementDecl;
using anch::xsd::detail::Particle;
using anch::xsd::detail::Simple;
using anch::xsd::detail::Value;
using anch::xsd::detail::checkValue;
using anch::xsd::detail::equals;
using anch::xsd::detail::normalize;
using anch::xsd::detail::parseAtomic;
using anch::xsd::detail::text;

namespace {

  const std::string XSI_URI = "http://www.w3.org/2001/XMLSchema-instance";
  const std::string XML_URI = "http://www.w3.org/XML/1998/namespace";

  // Validation +
  class Validation {
  private:
    const Compiled& _compiled;
    ReaderContext& _reader;

  public:
    Validation(const Compiled& compiled, ReaderContext& reader): _compiled(compiled), _reader(reader) {
      // Nothing to do
    }

    void
    document() {
      while(_reader.next() != anch::xml::EventType::START_ELEMENT) {
	// Prolog: processing instructions
      }
      const QName name{std::string(_reader.name().uri), std::string(_reader.name().local)};
      auto iter = _compiled.globals.find(name);
      if(iter == _compiled.globals.end()) {
	_reader.fail(ErrorCode::UNEXPECTED_FIELD, "element " + text(name) + " is not declared");
      }
      try {
	element(*iter->second);
      } catch(MappingError& error) {
	error.prependField(name.local);
	throw;
      }
      while(_reader.next() != anch::xml::EventType::END_DOCUMENT) {
	// Epilog: processing instructions
      }
    }

  private:
    [[noreturn]] void
    fail(ErrorCode code, const std::string& message, std::string_view field = {}) {
      try {
	_reader.fail(code, message);
      } catch(MappingError& error) {
	if(!field.empty()) {
	  error.prependField(field);
	}
	throw;
      }
    }

    void
    value(const anch::xsd::detail::Simple& type, std::string_view value, std::string_view field = {}) {
      if(auto error = checkValue(type, value) ; error) {
	fail(error->first, error->second, field);
      }
    }

    void
    fixed(const anch::xsd::detail::Simple& type, std::string_view value, const std::string& fixedValue,
	  std::string_view field = {}) {
      const std::string normalized = normalize(value, type.whiteSpace);
      Value parsed;
      if(type.item == nullptr) {
	parseAtomic(type, normalized, parsed);
      }
      if(!equals(type, normalized, parsed, normalize(fixedValue, type.whiteSpace))) {
	fail(ErrorCode::CONSTRAINT_VIOLATION, "value is not the fixed one '" + fixedValue + "'", field);
      }
    }

    /*! Validate the attributes: \c xsi:nil value */
    bool
    attributes(const ElementDecl& decl, const Complex* type) {
      bool nil = false;
      std::vector<bool> found(type == nullptr ? 0 : type->attributes.size(), false);
      for(const anch::xml::Attribute& attribute : _reader.attributes()) {
	const std::string field = "@" + std::string(attribute.name.local);
	if(attribute.name.uri == XSI_URI) {
	  const std::string_view local = attribute.name.local;
	  if(local == "nil") {
	    const std::string value = normalize(attribute.value, WhiteSpace::COLLAPSE);
	    if(value != "true" && value != "false" && value != "1" && value != "0") {
	      fail(ErrorCode::INVALID_FORMAT, "xsi:nil is not a boolean", field);
	    }
	    if(!decl.nillable) {
	      fail(ErrorCode::UNEXPECTED_FIELD, "element is not nillable", field);
	    }
	    nil = value == "true" || value == "1";
	  } else if(local == "type") {
	    fail(ErrorCode::UNEXPECTED_FIELD, "xsi:type is not supported", field);
	  } else if(local != "schemaLocation" && local != "noNamespaceSchemaLocation") {
	    fail(ErrorCode::UNEXPECTED_FIELD, "attribute xsi:" + std::string(local) + " is not declared", field);
	  }
	  continue;
	}
	if(attribute.name.uri == XML_URI || (type != nullptr && type->any)) {
	  continue;
	}
	std::size_t index = 0;
	while(type != nullptr && index < type->attributes.size()
	      && (type->attributes[index].name.uri != attribute.name.uri
		  || type->attributes[index].name.local != attribute.name.local)) {
	  ++index;
	}
	if(type == nullptr || index == type->attributes.size()) {
	  fail(ErrorCode::UNEXPECTED_FIELD, "attribute '" + std::string(attribute.name.local) + "' is not declared",
	       field);
	}
	const AttributeDecl& declaration = type->attributes[index];
	found[index] = true;
	this->value(*declaration.type, attribute.value, field);
	if(declaration.fixed) {
	  fixed(*declaration.type, attribute.value, *declaration.fixed, field);
	}
      }
      for(std::size_t index = 0 ; index < found.size() ; ++index) {
	if(type->attributes[index].required && !found[index]) {
	  fail(ErrorCode::MISSING_FIELD, "required attribute is missing", "@" + type->attributes[index].name.local);
	}
      }
      return nil;
    }

    /*! Text content (no child element) */
    std::string
    content() {
      std::string res;
      while(true) {
	switch(_reader.next()) {
	case anch::xml::EventType::TEXT:
	  res += _reader.text();
	  break;
	case anch::xml::EventType::START_ELEMENT:
	  fail(ErrorCode::UNEXPECTED_FIELD, "unexpected element '" + std::string(_reader.name().local)
	       + "' in a simple content");
	case anch::xml::EventType::END_ELEMENT:
	  return res;
	default:
	  break;
	}
      }
    }

    void
    simpleContent(const ElementDecl& decl, const anch::xsd::detail::Simple& type) {
      std::string content = this->content();
      if(content.empty() && (decl.fixed || decl.defaultValue)) {
	content = decl.fixed ? *decl.fixed : *decl.defaultValue;
      }
      value(type, content);
      if(decl.fixed) {
	fixed(type, content, *decl.fixed);
      }
    }

    void
    element(const ElementDecl& decl) {
      const bool nil = attributes(decl, decl.complex);
      if(nil) {
	if(decl.fixed) {
	  fail(ErrorCode::CONSTRAINT_VIOLATION, "a nil element has no fixed value");
	}
	while(true) {
	  const anch::xml::EventType event = _reader.next();
	  if(event == anch::xml::EventType::END_ELEMENT) {
	    return;
	  }
	  if(event == anch::xml::EventType::TEXT || event == anch::xml::EventType::START_ELEMENT) {
	    fail(ErrorCode::INVALID_FORMAT, "a nil element has no content");
	  }
	}
      }
      if(decl.simple != nullptr) {
	simpleContent(decl, *decl.simple);
	return;
      }
      const Complex& type = *decl.complex;
      if(type.any) {
	_reader.skip();
	return;
      }
      if(type.simpleContent) {
	try {
	  simpleContent(decl, *type.text);
	} catch(MappingError& error) {
	  if(error.getPath().empty()) {
	    error.prependField("text()"); // as the objects mapping
	  }
	  throw;
	}
	return;
      }
      sequence(type);
    }

    void
    missing(const Particle& particle) {
      fail(ErrorCode::MISSING_FIELD, "required element is missing", particle.element->name.local);
    }

    void
    sequence(const Complex& type) {
      std::size_t index = 0;
      std::size_t count = 0;
      while(true) {
	const anch::xml::EventType event = _reader.next();
	if(event == anch::xml::EventType::END_ELEMENT) {
	  break;
	}
	if(event == anch::xml::EventType::TEXT) {
	  if(type.sequence.empty() || !_reader.whitespace()) {
	    fail(ErrorCode::INVALID_FORMAT, type.sequence.empty() ? "an empty element has no content" : "unexpected text");
	  }
	  continue;
	}
	if(event != anch::xml::EventType::START_ELEMENT) {
	  continue;
	}
	const std::string_view uri = _reader.name().uri;
	const std::string_view local = _reader.name().local;
	while(index < type.sequence.size()) {
	  const Particle& particle = type.sequence[index];
	  if(particle.element->name.uri == uri && particle.element->name.local == local
	     && (!particle.maxOccurs || count < *particle.maxOccurs)) {
	    break;
	  }
	  if(count < particle.minOccurs) {
	    if(particle.element->name.uri == uri && particle.element->name.local == local) {
	      break; // maxOccurs reached: unexpected element below
	    }
	    missing(particle);
	  }
	  ++index;
	  count = 0;
	}
	if(index == type.sequence.size() || (type.sequence[index].maxOccurs && count >= *type.sequence[index].maxOccurs)) {
	  fail(ErrorCode::UNEXPECTED_FIELD, "element '" + std::string(local) + "' is not expected");
	}
	const Particle& particle = type.sequence[index];
	++count;
	const std::string name(local);
	try {
	  element(*particle.element);
	} catch(MappingError& error) {
	  if(!particle.maxOccurs || *particle.maxOccurs > 1) {
	    error.prependIndex(count);
	  }
	  error.prependField(name);
	  throw;
	}
      }
      for( ; index < type.sequence.size() ; ++index, count = 0) {
	if(count < type.sequence[index].minOccurs) {
	  missing(type.sequence[index]);
	}
      }
    }
  };
  // Validation -

}


anch::xsd::Validator::Validator(const SchemaSet& schemas) {
  auto compiled = std::make_shared<Compiled>();
  anch::xsd::detail::compile(schemas, *compiled);
  _compiled = std::move(compiled);
}

void
anch::xsd::Validator::validate(std::istream& input, const anch::xml::MappingOptions& options) const {
  anch::xml::MappingOptions readOptions = options;
  readOptions.read_comments = false;
  ReaderContext reader(input, readOptions);
  Validation(*_compiled, reader).document();
}

void
anch::xsd::Validator::validate(std::string_view document, const anch::xml::MappingOptions& options) const {
  std::istringstream input{std::string(document)};
  validate(input, options);
}

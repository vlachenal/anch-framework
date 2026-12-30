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
#include "xsd/detail/compiled.hpp"

#include <algorithm>
#include <cmath>
#include <regex>

#include "xsd/validator.hpp"

using anch::xml::ErrorCode;
using anch::xsd::QName;
using anch::xsd::SchemaError;
using anch::xsd::SchemaSet;
using anch::xsd::TypeRef;
using anch::xsd::WhiteSpace;
using anch::xsd::detail::AttributeDecl;
using anch::xsd::detail::Builtin;
using anch::xsd::detail::Compiled;
using anch::xsd::detail::Complex;
using anch::xsd::detail::Decimal;
using anch::xsd::detail::ElementDecl;
using anch::xsd::detail::Particle;
using anch::xsd::detail::Primitive;
using anch::xsd::detail::Simple;
using anch::xsd::detail::Step;
using anch::xsd::detail::Value;
using anch::xsd::detail::builtin;
using anch::xsd::detail::checkValue;
using anch::xsd::detail::compare;
using anch::xsd::detail::equals;
using anch::xsd::detail::normalize;
using anch::xsd::detail::parseAtomic;
using anch::xsd::detail::parseDecimal;
using anch::xsd::detail::parseFloat;
using anch::xsd::detail::text;

namespace {

  // Values +
  /*! Comparison with a bound: < 0, 0, > 0, std::nullopt when the values are not comparable (NaN) */
  std::optional<int>
  compareBound(const Simple& type, const Value& parsed, std::string_view bound) {
    if(type.builtin->primitive == Primitive::DECIMAL) {
      return compare(*parsed.decimal, *parseDecimal(bound, false));
    }
    const double value = *parsed.number;
    const double other = *parseFloat(bound);
    if(std::isnan(value) || std::isnan(other)) {
      return std::nullopt;
    }
    return (value < other) ? -1 : (value > other ? 1 : 0);
  }

  /*! Check the facets of a step: error message */
  std::optional<std::string>
  checkStep(const Simple& type, const Step& step, std::string_view value, const Value& parsed, std::size_t length) {
    if(step.length && length != *step.length) {
      return "length " + std::to_string(length) + " is not " + std::to_string(*step.length);
    }
    if(step.minLength && length < *step.minLength) {
      return "length " + std::to_string(length) + " is lower than minLength " + std::to_string(*step.minLength);
    }
    if(step.maxLength && length > *step.maxLength) {
      return "length " + std::to_string(length) + " is greater than maxLength " + std::to_string(*step.maxLength);
    }
    if(!step.patterns.empty() && std::none_of(step.patterns.begin(), step.patterns.end(), [value](const auto& pattern) {
      return (*pattern.second.matcher)(value);
    })) {
      return "'" + std::string(value) + "' does not match pattern '" + step.patterns.front().first + "'";
    }
    if(!step.enumeration.empty() && std::none_of(step.enumeration.begin(), step.enumeration.end(),
						 [&type, value, &parsed](const std::string& allowed) {
						   return equals(type, value, parsed, allowed);
						 })) {
      return "'" + std::string(value) + "' is not an enumerated value";
    }
    const auto bound = [&type, &parsed, &value](const std::optional<std::string>& facet, std::string_view name,
						auto accept) -> std::optional<std::string> {
      if(!facet) {
	return std::nullopt;
      }
      const std::optional<int> res = compareBound(type, parsed, *facet);
      if(!res || !accept(*res)) {
	return "'" + std::string(value) + "' does not respect " + std::string(name) + " " + *facet;
      }
      return std::nullopt;
    };
    if(auto error = bound(step.minInclusive, "minInclusive", [](int res) { return res >= 0; }) ; error) {
      return error;
    }
    if(auto error = bound(step.minExclusive, "minExclusive", [](int res) { return res > 0; }) ; error) {
      return error;
    }
    if(auto error = bound(step.maxInclusive, "maxInclusive", [](int res) { return res <= 0; }) ; error) {
      return error;
    }
    if(auto error = bound(step.maxExclusive, "maxExclusive", [](int res) { return res < 0; }) ; error) {
      return error;
    }
    if(step.totalDigits && parsed.decimal
       && std::max<std::size_t>(1, parsed.decimal->integer.size() + parsed.decimal->fraction.size()) > *step.totalDigits) {
      return "'" + std::string(value) + "' has more than " + std::to_string(*step.totalDigits) + " digits";
    }
    if(step.fractionDigits && parsed.decimal && parsed.decimal->fraction.size() > *step.fractionDigits) {
      return "'" + std::string(value) + "' has more than " + std::to_string(*step.fractionDigits) + " fraction digits";
    }
    return std::nullopt;
  }
  // Values -

  // Compilation +
  class Compiler {
  private:
    const SchemaSet& _schemas;
    Compiled& _compiled;

  public:
    Compiler(const SchemaSet& schemas, Compiled& compiled): _schemas(schemas), _compiled(compiled) {
      Complex& any = _compiled.complexes.emplace_back();
      any.any = true;
      any.compiled = true;
      _compiled.anyType = &any;
    }

    void
    compile() {
      for(const auto& [uri, schema] : _schemas.schemas()) {
	for(const anch::xsd::Element& element : schema.elements) {
	  global(QName{uri, element.name});
	}
	for(const anch::xsd::ComplexType& type : schema.complexTypes) {
	  complexNamed(QName{uri, type.name});
	}
	for(const anch::xsd::SimpleType& type : schema.simpleTypes) {
	  simpleNamed(QName{uri, type.name});
	}
      }
    }

  private:
    [[noreturn]] static void
    fail(const std::string& path, const std::string& message) {
      throw SchemaError(path, message);
    }

    // Simple types +
    const Simple*
    simpleNamed(const QName& name) {
      auto iter = _compiled.namedSimples.find(name);
      if(iter != _compiled.namedSimples.end()) {
	return iter->second;
      }
      if(name.uri == anch::xsd::XS_URI) {
	const Builtin* type = builtin(name.local);
	if(type == nullptr) {
	  return nullptr;
	}
	Simple& res = _compiled.simples.emplace_back();
	res.name = text(name);
	if(!type->item.empty()) {
	  res.item = simpleNamed(QName{name.uri, std::string(type->item)});
	  res.whiteSpace = WhiteSpace::COLLAPSE;
	  res.steps.emplace_back().minLength = 1;
	} else {
	  res.builtin = type;
	  res.whiteSpace = type->whiteSpace;
	}
	_compiled.namedSimples.emplace(name, &res);
	return &res;
      }
      const anch::xsd::SimpleType* type = _schemas.simpleType(name);
      if(type == nullptr) {
	return nullptr;
      }
      if(!_compiled.compilingSimples.insert(name).second) {
	fail(text(name), "simple type derives from itself");
      }
      const Simple* res = simple(*type, text(name));
      _compiled.compilingSimples.erase(name);
      _compiled.namedSimples.emplace(name, res);
      return res;
    }

    const Simple*
    simpleRef(const TypeRef& ref, const std::string& path) {
      if(ref.simple) {
	return simple(*ref.simple, path);
      }
      if(ref.complex) {
	fail(path, "a simple type is expected");
      }
      if(ref.name.empty()) {
	return simpleNamed(QName{std::string(anch::xsd::XS_URI), "anySimpleType"});
      }
      const Simple* res = simpleNamed(ref.name);
      if(res == nullptr) {
	fail(path, "simple type " + text(ref.name) + " is not found");
      }
      return res;
    }

    const Simple*
    simple(const anch::xsd::SimpleType& type, const std::string& path) {
      const std::string name = type.name.empty() ? path : type.name;
      const Simple* base = simpleRef(type.base, path);
      Simple res;
      if(type.list) {
	if(base->item != nullptr) {
	  fail(path, "list of a list type");
	}
	res.item = base;
	res.whiteSpace = WhiteSpace::COLLAPSE;
      } else {
	res = *base;
      }
      res.name = name;
      const anch::xsd::Facets& facets = type.facets;
      if(!facets.empty()) {
	Step step;
	const bool list = res.item != nullptr;
	const Primitive primitive = list ? Primitive::STRING : res.builtin->primitive;
	const bool lengths = list || primitive == Primitive::STRING || primitive == Primitive::ANY_URI
	  || primitive == Primitive::HEX_BINARY || primitive == Primitive::BASE64_BINARY || primitive == Primitive::QNAME
	  || primitive == Primitive::ANY;
	const bool numeric = !list && (primitive == Primitive::DECIMAL || primitive == Primitive::FLOAT);
	const bool bounds = facets.minInclusive || facets.maxInclusive || facets.minExclusive || facets.maxExclusive;
	if((facets.length || facets.minLength || facets.maxLength) && !lengths) {
	  fail(path, "length facets do not apply to " + name);
	}
	if((facets.totalDigits || facets.fractionDigits) && (list || primitive != Primitive::DECIMAL)) {
	  fail(path, "digits facets do not apply to " + name);
	}
	if(bounds && !numeric) {
	  fail(path, "bounds facets of " + name + " are not supported (numeric types only)");
	}
	step.length = facets.length;
	step.minLength = facets.minLength;
	step.maxLength = facets.maxLength;
	step.totalDigits = facets.totalDigits;
	step.fractionDigits = facets.fractionDigits;
	for(const std::string& pattern : facets.patterns) {
	  try {
	    step.patterns.emplace_back(pattern, anch::val::xsdPattern(pattern));
	  } catch(const std::invalid_argument& error) {
	    fail(path, error.what());
	  } catch(const std::regex_error& error) {
	    fail(path, "invalid pattern '" + pattern + "': " + error.what());
	  }
	}
	if(facets.whiteSpace) {
	  res.whiteSpace = *facets.whiteSpace;
	}
	for(const std::string& value : facets.enumeration) {
	  step.enumeration.push_back(normalize(value, res.whiteSpace));
	}
	const auto bound = [&path, primitive](const std::optional<std::string>& facet) {
	  if(!facet) {
	    return facet;
	  }
	  const std::string value = normalize(*facet, WhiteSpace::COLLAPSE);
	  const bool valid = (primitive == Primitive::DECIMAL) ? parseDecimal(value, false).has_value()
	    : parseFloat(value).has_value();
	  if(!valid) {
	    fail(path, "invalid bound '" + *facet + "'");
	  }
	  return std::optional<std::string>(value);
	};
	step.minInclusive = bound(facets.minInclusive);
	step.maxInclusive = bound(facets.maxInclusive);
	step.minExclusive = bound(facets.minExclusive);
	step.maxExclusive = bound(facets.maxExclusive);
	res.steps.push_back(std::move(step));
      }
      return &_compiled.simples.emplace_back(std::move(res));
    }
    // Simple types -

    // Complex types +
    /*! Named complex type (derivation: base of an extension, which has to be compiled) */
    Complex*
    complexNamed(const QName& name, bool derivation = false) {
      auto iter = _compiled.namedComplexes.find(name);
      if(iter != _compiled.namedComplexes.end()) {
	if(derivation && iter->second->compiling) {
	  fail(text(name), "complex type derives from itself");
	}
	return iter->second;
      }
      if(name.uri == anch::xsd::XS_URI && name.local == "anyType") {
	return const_cast<Complex*>(_compiled.anyType);
      }
      const anch::xsd::ComplexType* type = _schemas.complexType(name);
      if(type == nullptr) {
	return nullptr;
      }
      Complex& res = _compiled.complexes.emplace_back();
      _compiled.namedComplexes.emplace(name, &res);
      complex(*type, name.uri, text(name), res);
      return &res;
    }

    void
    complex(const anch::xsd::ComplexType& type, const std::string& target, const std::string& path, Complex& res) {
      res.compiling = true;
      if(type.simpleContent) {
	res.simpleContent = true;
	if(const Complex* base = complexNamed(type.base, true) ; base != nullptr) {
	  if(!base->simpleContent) {
	    fail(path, "simple content extension of " + text(type.base) + " which has no simple content");
	  }
	  res.text = base->text;
	  res.attributes = base->attributes;
	} else {
	  res.text = simpleRef(TypeRef{type.base, {}, {}}, path);
	}
      } else if(!type.base.empty()) {
	const Complex* base = complexNamed(type.base, true);
	if(base == nullptr) {
	  fail(path, "complex type " + text(type.base) + " is not found");
	}
	if(base->simpleContent || base->any) {
	  fail(path, "complex content extension of " + text(type.base) + " is not supported");
	}
	res.sequence = base->sequence;
	res.attributes = base->attributes;
      }
      for(const anch::xsd::Element& element : type.sequence) {
	res.sequence.push_back(particle(element, target, path));
      }
      for(const anch::xsd::Attribute& attribute : type.attributes) {
	AttributeDecl decl = this->attribute(attribute, target, path);
	if(std::any_of(res.attributes.begin(), res.attributes.end(),
		       [&decl](const AttributeDecl& other) { return other.name == decl.name; })) {
	  fail(path, "attribute " + text(decl.name) + " is declared twice");
	}
	res.attributes.push_back(std::move(decl));
      }
      res.compiling = false;
      res.compiled = true;
    }

    AttributeDecl
    attribute(const anch::xsd::Attribute& attribute, const std::string& target, const std::string& path) {
      AttributeDecl res;
      const anch::xsd::Attribute* declaration = &attribute;
      if(!attribute.ref.empty()) {
	declaration = _schemas.attribute(attribute.ref);
	if(declaration == nullptr) {
	  fail(path, "attribute " + text(attribute.ref) + " is not found");
	}
	res.name = attribute.ref;
      } else {
	res.name = QName{attribute.qualified ? target : std::string(), attribute.name};
      }
      res.required = attribute.required;
      res.type = simpleRef(declaration->type, path + "/@" + res.name.local);
      res.defaultValue = attribute.defaultValue ? attribute.defaultValue : declaration->defaultValue;
      res.fixed = attribute.fixed ? attribute.fixed : declaration->fixed;
      checkValues(res.type, res.defaultValue, res.fixed, path + "/@" + res.name.local);
      return res;
    }

    void
    checkValues(const Simple* type, const std::optional<std::string>& defaultValue,
		const std::optional<std::string>& fixed, const std::string& path) {
      for(const std::optional<std::string>& value : {defaultValue, fixed}) {
	if(value && type != nullptr) {
	  if(auto error = checkValue(*type, *value) ; error) {
	    fail(path, "invalid value constraint: " + error->second);
	  }
	}
      }
    }

    Particle
    particle(const anch::xsd::Element& element, const std::string& target, const std::string& path) {
      Particle res;
      res.minOccurs = element.minOccurs;
      res.maxOccurs = element.maxOccurs;
      if(!element.ref.empty()) {
	res.element = global(element.ref);
	if(res.element == nullptr) {
	  fail(path, "element " + text(element.ref) + " is not found");
	}
      } else {
	ElementDecl& decl = _compiled.elements.emplace_back();
	decl.name = QName{element.qualified ? target : std::string(), element.name};
	declare(decl, element, target, path + "/" + element.name);
	res.element = &decl;
      }
      return res;
    }

    const ElementDecl*
    global(const QName& name) {
      auto iter = _compiled.globals.find(name);
      if(iter != _compiled.globals.end()) {
	return iter->second;
      }
      const anch::xsd::Element* element = _schemas.element(name);
      if(element == nullptr) {
	return nullptr;
      }
      ElementDecl& decl = _compiled.elements.emplace_back();
      decl.name = name;
      _compiled.globals.emplace(name, &decl);
      declare(decl, *element, name.uri, text(name));
      return &decl;
    }

    void
    declare(ElementDecl& decl, const anch::xsd::Element& element, const std::string& target,
	    const std::string& path) {
      decl.nillable = element.nillable;
      decl.defaultValue = element.defaultValue;
      decl.fixed = element.fixed;
      if(element.type.complex) {
	Complex& type = _compiled.complexes.emplace_back();
	complex(*element.type.complex, target, path, type);
	decl.complex = &type;
      } else if(element.type.simple) {
	decl.simple = simple(*element.type.simple, path);
      } else if(element.type.name.empty()) {
	decl.complex = _compiled.anyType;
      } else if(const Complex* type = complexNamed(element.type.name) ; type != nullptr) {
	decl.complex = type;
      } else {
	decl.simple = simpleRef(element.type, path);
      }
      const Simple* text = (decl.simple != nullptr) ? decl.simple
	: (decl.complex->simpleContent ? decl.complex->text : nullptr);
      if((decl.defaultValue || decl.fixed) && text == nullptr) {
	fail(path, "value constraint of an element without simple content");
      }
      checkValues(text, decl.defaultValue, decl.fixed, path);
    }
    // Complex types -
  };
  // Compilation -

}

std::string
anch::xsd::detail::text(const QName& name) {
  if(name.uri == anch::xsd::XS_URI) {
    return "xs:" + name.local;
  }
  return name.uri.empty() ? name.local : "{" + name.uri + "}" + name.local;
}

bool
anch::xsd::detail::equals(const Simple& type, std::string_view value, const Value& parsed, std::string_view other) {
  if(type.item != nullptr) {
    return value == other;
  }
  switch(type.builtin->primitive) {
  case Primitive::DECIMAL: {
    const std::optional<Decimal> decimal = parseDecimal(other, false);
    return decimal && parsed.decimal && compare(*parsed.decimal, *decimal) == 0;
  }
  case Primitive::FLOAT: {
    const std::optional<double> number = parseFloat(other);
    return number && parsed.number
      && (*number == *parsed.number || (std::isnan(*number) && std::isnan(*parsed.number)));
  }
  case Primitive::BOOLEAN:
    return (value == "true" || value == "1") == (other == "true" || other == "1");
  default:
    return value == other;
  }
}

std::optional<std::pair<ErrorCode, std::string>>
anch::xsd::detail::checkValue(const Simple& type, std::string_view raw) {
  const std::string value = normalize(raw, type.whiteSpace);
  Value parsed;
  std::size_t length = 0;
  if(type.item != nullptr) {
    std::size_t start = 0;
    while(start < value.size()) {
      std::size_t end = value.find(' ', start);
      if(end == std::string::npos) {
	end = value.size();
      }
      if(auto error = checkValue(*type.item, std::string_view(value).substr(start, end - start)) ; error) {
	return error;
      }
      ++length;
      start = end + 1;
    }
  } else {
    if(std::optional<std::string> error = parseAtomic(type, value, parsed) ; error) {
      return std::make_pair(ErrorCode::INVALID_FORMAT, *error);
    }
    length = parsed.length;
  }
  for(const Step& step : type.steps) {
    if(std::optional<std::string> error = checkStep(type, step, value, parsed, length) ; error) {
      return std::make_pair(ErrorCode::CONSTRAINT_VIOLATION, *error);
    }
  }
  return std::nullopt;
}

void
anch::xsd::detail::compile(const SchemaSet& schemas, Compiled& compiled) {
  Compiler(schemas, compiled).compile();
}

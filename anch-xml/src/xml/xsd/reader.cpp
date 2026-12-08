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

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <set>
#include <utility>

#include "xml/dom.hpp"

using anch::xml::xsd::Attribute;
using anch::xml::xsd::ComplexType;
using anch::xml::xsd::Element;
using anch::xml::xsd::Facets;
using anch::xml::xsd::QName;
using anch::xml::xsd::Resolver;
using anch::xml::xsd::Schema;
using anch::xml::xsd::SchemaError;
using anch::xml::xsd::SchemaSet;
using anch::xml::xsd::SimpleType;
using anch::xml::xsd::Source;
using anch::xml::xsd::TypeRef;
using anch::xml::xsd::WhiteSpace;

using DomElement = anch::xml::dom::Element;

namespace {

  /*! Context shared by the documents of a schema set */
  struct Context {
    SchemaSet& set;
    const Resolver& resolver;
    const anch::xml::MappingOptions& options;
    std::set<std::string> loaded;
  };

  /*! XML white space */
  bool
  isSpace(char c) noexcept {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
  }

  /*! Value without leading and trailing white spaces */
  std::string_view
  trim(std::string_view value) noexcept {
    while(!value.empty() && isSpace(value.front())) {
      value.remove_prefix(1);
    }
    while(!value.empty() && isSpace(value.back())) {
      value.remove_suffix(1);
    }
    return value;
  }

  /*! Reader of a schema document */
  class DocumentReader {
  private:
    Context& _context;

    /*! Resolved location (base of the relative locations) */
    std::string _resolved;

    /*! Location of the document (errors) */
    std::string _location;

    /*! Target namespace */
    std::string _target;

    /*! elementFormDefault="qualified" */
    bool _elementQualified = false;

    /*! attributeFormDefault="qualified" */
    bool _attributeQualified = false;

    /*! In scope namespace declarations */
    std::vector<std::pair<std::string, std::string>> _namespaces;

    /*! Path of the current component */
    std::vector<std::string> _path;

    /*! Component scope: namespace declarations and path */
    class Scope {
    private:
      DocumentReader& _reader;
      std::size_t _namespaces;

    public:
      Scope(DocumentReader& reader, const DomElement& element): _reader(reader), _namespaces(reader._namespaces.size()) {
	for(const anch::xml::dom::Namespace& declaration : element.namespaces()) {
	  _reader._namespaces.emplace_back(declaration.prefix, declaration.uri);
	}
	std::string segment = element.qualifiedName();
	std::optional<std::string_view> name = element.attribute("name");
	if(name) {
	  segment += "[@name='" + std::string(*name) + "']";
	}
	_reader._path.push_back(std::move(segment));
      }

      ~Scope() {
	_reader._namespaces.resize(_namespaces);
	_reader._path.pop_back();
      }

      Scope(const Scope&) = delete;
    };

  public:
    DocumentReader(Context& context, std::string resolved, std::string location):
      _context(context), _resolved(std::move(resolved)), _location(std::move(location)) {
      // Nothing to do
    }

    void
    read(std::istream& input, const std::optional<std::string>& expected) {
      const anch::xml::dom::Document document = anch::xml::dom::parse(input, _context.options);
      const DomElement& root = document.root();
      Scope scope(*this, root);
      if(root.uri() != anch::xml::xsd::XS_URI || root.local() != "schema") {
	fail("the root element is not xs:schema");
      }
      checkAttributes(root, {"targetNamespace", "elementFormDefault", "attributeFormDefault", "version", "id",
			     "blockDefault", "finalDefault"});
      _target = std::string(root.attribute("targetNamespace").value_or(""));
      if(expected && *expected != _target) {
	fail("target namespace '" + _target + "' is not the expected one ('" + *expected + "')");
      }
      _elementQualified = form(root, "elementFormDefault", false);
      _attributeQualified = form(root, "attributeFormDefault", false);
      Schema& schema = _context.set.schema(_target);
      if(schema.location.empty()) {
	schema.location = _location;
      }
      for(const DomElement* child : children(root)) {
	Scope childScope(*this, *child);
	const std::string& local = child->local();
	if(local == "annotation") {
	  append(schema.documentation, documentation(*child));
	} else if(local == "import") {
	  checkAttributes(*child, {"namespace", "schemaLocation", "id"});
	  checkAnnotationOnly(*child);
	  const std::string uri(child->attribute("namespace").value_or(""));
	  const std::string location(child->attribute("schemaLocation").value_or(""));
	  if(uri == _target) {
	    fail("a schema can not import its target namespace");
	  }
	  if(std::find_if(schema.imports.begin(), schema.imports.end(),
			  [&uri](const anch::xml::xsd::Import& import) { return import.uri == uri; }) == schema.imports.end()) {
	    schema.imports.push_back(anch::xml::xsd::Import{uri, location});
	  }
	  if(!location.empty() && _context.resolver) {
	    load(location, uri);
	  }
	} else if(local == "include") {
	  checkAttributes(*child, {"schemaLocation", "id"});
	  checkAnnotationOnly(*child);
	  const std::optional<std::string_view> location = child->attribute("schemaLocation");
	  if(!location) {
	    fail("xs:include without schemaLocation");
	  }
	  if(!_context.resolver) {
	    fail("xs:include needs a resolver");
	  }
	  load(std::string(*location), _target);
	} else if(local == "element") {
	  Element element = globalElement(*child);
	  if(std::any_of(schema.elements.begin(), schema.elements.end(),
			 [&element](const Element& other) { return other.name == element.name; })) {
	    fail("element '" + element.name + "' is declared twice");
	  }
	  schema.elements.push_back(std::move(element));
	} else if(local == "attribute") {
	  Attribute attribute = this->attribute(*child, true);
	  if(std::any_of(schema.attributes.begin(), schema.attributes.end(),
			 [&attribute](const Attribute& other) { return other.name == attribute.name; })) {
	    fail("attribute '" + attribute.name + "' is declared twice");
	  }
	  schema.attributes.push_back(std::move(attribute));
	} else if(local == "complexType") {
	  ComplexType type = complexType(*child, true);
	  checkTypeName(schema, type.name);
	  schema.complexTypes.push_back(std::move(type));
	} else if(local == "simpleType") {
	  SimpleType type = simpleType(*child, true);
	  checkTypeName(schema, type.name);
	  schema.simpleTypes.push_back(std::move(type));
	} else {
	  unsupported(*child);
	}
      }
    }

  private:
    // Errors +
    std::string
    path() const {
      std::string path;
      for(const std::string& segment : _path) {
	path += '/' + segment;
      }
      return _location.empty() ? path : _location + ':' + path;
    }

    [[noreturn]] void
    fail(const std::string& message) const {
      throw SchemaError(path(), message);
    }

    [[noreturn]] void
    unsupported(const DomElement& element) const {
      throw SchemaError(path(), element.qualifiedName() + " is not supported");
    }
    // Errors -

    // Documents +
    void
    load(const std::string& location, const std::string& expected) {
      if(!_context.resolver) {
	return;
      }
      Source source = _context.resolver(location, _resolved);
      if(!source.input) {
	fail("schema '" + location + "' is not found");
      }
      if(!_context.loaded.insert(source.location).second) {
	return;
      }
      DocumentReader(_context, source.location, location).read(*source.input, expected);
    }
    // Documents -

    // Syntax +
    std::vector<const DomElement*>
    children(const DomElement& element) const {
      std::vector<const DomElement*> res;
      for(const anch::xml::dom::Node& node : element.children()) {
	if(const DomElement* child = node.element() ; child != nullptr) {
	  if(child->uri() != anch::xml::xsd::XS_URI) {
	    fail("element '" + child->qualifiedName() + "' is not in the XML Schema namespace");
	  }
	  res.push_back(child);
	} else if(const anch::xml::dom::Text* text = node.text() ; text != nullptr) {
	  if(!trim(text->value).empty()) {
	    fail("unexpected text");
	  }
	}
      }
      return res;
    }

    void
    checkAttributes(const DomElement& element, std::initializer_list<std::string_view> allowed) const {
      for(const anch::xml::dom::Attribute& attribute : element.attributes()) {
	if(!attribute.uri.empty()) {
	  continue; // attributes of other namespaces are allowed (xml:lang, annotations)
	}
	if(std::find(allowed.begin(), allowed.end(), attribute.local) == allowed.end()) {
	  fail("attribute '" + attribute.local + "' is not supported");
	}
      }
    }

    void
    checkAnnotationOnly(const DomElement& element) const {
      for(const DomElement* child : children(element)) {
	if(child->local() != "annotation") {
	  unsupported(*child);
	}
      }
    }

    void
    checkTypeName(const Schema& schema, const std::string& name) const {
      const auto same = [&name](const auto& type) { return type.name == name; };
      if(std::any_of(schema.complexTypes.begin(), schema.complexTypes.end(), same)
	 || std::any_of(schema.simpleTypes.begin(), schema.simpleTypes.end(), same)) {
	fail("type '" + name + "' is declared twice");
      }
    }

    std::string
    required(const DomElement& element, std::string_view name) const {
      std::optional<std::string_view> value = element.attribute(name);
      if(!value) {
	fail("attribute '" + std::string(name) + "' is missing");
      }
      return std::string(*value);
    }

    bool
    boolean(const DomElement& element, std::string_view name, bool value) const {
      std::optional<std::string_view> text = element.attribute(name);
      if(!text) {
	return value;
      }
      const std::string_view trimmed = trim(*text);
      if(trimmed == "true" || trimmed == "1") {
	return true;
      }
      if(trimmed == "false" || trimmed == "0") {
	return false;
      }
      fail("attribute '" + std::string(name) + "' is not a boolean");
    }

    bool
    form(const DomElement& element, std::string_view name, bool value) const {
      std::optional<std::string_view> text = element.attribute(name);
      if(!text) {
	return value;
      }
      const std::string_view trimmed = trim(*text);
      if(trimmed != "qualified" && trimmed != "unqualified") {
	fail("attribute '" + std::string(name) + "' is neither qualified nor unqualified");
      }
      return trimmed == "qualified";
    }

    std::size_t
    integer(std::string_view text, std::string_view name) const {
      const std::string_view trimmed = trim(text);
      std::size_t value = 0;
      const auto [end, error] = std::from_chars(trimmed.data(), trimmed.data() + trimmed.size(), value);
      if(trimmed.empty() || error != std::errc() || end != trimmed.data() + trimmed.size()) {
	fail("'" + std::string(name) + "' is not a non negative integer");
      }
      return value;
    }

    QName
    qname(std::string_view text) const {
      const std::string_view value = trim(text);
      const std::size_t colon = value.find(':');
      const std::string_view prefix = (colon == std::string_view::npos) ? std::string_view() : value.substr(0, colon);
      const std::string_view local = (colon == std::string_view::npos) ? value : value.substr(colon + 1);
      if(local.empty() || local.find(':') != std::string_view::npos || (colon != std::string_view::npos && prefix.empty())) {
	fail("'" + std::string(value) + "' is not a qualified name");
      }
      for(auto iter = _namespaces.rbegin() ; iter != _namespaces.rend() ; ++iter) {
	if(iter->first == prefix) {
	  return QName{iter->second, std::string(local)};
	}
      }
      if(prefix == "xml") {
	return QName{"http://www.w3.org/XML/1998/namespace", std::string(local)};
      }
      if(!prefix.empty()) {
	fail("prefix '" + std::string(prefix) + "' is not declared");
      }
      return QName{"", std::string(local)};
    }

    static void
    append(std::string& documentation, const std::string& text) {
      if(!text.empty()) {
	documentation += (documentation.empty() ? "" : "\n") + text;
      }
    }

    std::string
    documentation(const DomElement& annotation) const {
      checkAttributes(annotation, {"id"});
      std::string res;
      for(const DomElement* child : children(annotation)) {
	if(child->local() == "documentation") {
	  append(res, child->text());
	} else if(child->local() != "appinfo") {
	  unsupported(*child);
	}
      }
      return res;
    }
    // Syntax -

    // Components +
    /*! Annotation and anonymous type of an element or an attribute */
    void
    declarationContent(const DomElement& element, TypeRef& type, std::string& doc, bool complex) {
      const bool named = element.attribute("type").has_value();
      for(const DomElement* child : children(element)) {
	Scope scope(*this, *child);
	const std::string& local = child->local();
	if(local == "annotation") {
	  append(doc, documentation(*child));
	} else if(local == "simpleType" || (complex && local == "complexType")) {
	  if(named || !type.empty()) {
	    fail("a declaration has one type");
	  }
	  if(local == "simpleType") {
	    type.simple = std::make_shared<SimpleType>(simpleType(*child, false));
	  } else {
	    type.complex = std::make_shared<ComplexType>(complexType(*child, false));
	  }
	} else {
	  unsupported(*child);
	}
      }
      if(named) {
	type.name = qname(*element.attribute("type"));
      }
    }

    void
    values(const DomElement& element, std::optional<std::string>& defaultValue, std::optional<std::string>& fixed) const {
      if(std::optional<std::string_view> value = element.attribute("default") ; value) {
	defaultValue = std::string(*value);
      }
      if(std::optional<std::string_view> value = element.attribute("fixed") ; value) {
	fixed = std::string(*value);
      }
      if(defaultValue && fixed) {
	fail("default and fixed values are exclusive");
      }
    }

    Element
    globalElement(const DomElement& element) {
      checkAttributes(element, {"name", "type", "nillable", "default", "fixed", "id", "block", "final", "abstract",
				"substitutionGroup"});
      if(boolean(element, "abstract", false) || element.attribute("substitutionGroup")) {
	fail("abstract elements and substitution groups are not supported");
      }
      Element res;
      res.name = required(element, "name");
      res.nillable = boolean(element, "nillable", false);
      values(element, res.defaultValue, res.fixed);
      declarationContent(element, res.type, res.documentation, true);
      return res;
    }

    Element
    localElement(const DomElement& element) {
      checkAttributes(element, {"name", "ref", "type", "minOccurs", "maxOccurs", "nillable", "default", "fixed",
				"form", "id", "block"});
      Element res;
      if(std::optional<std::string_view> min = element.attribute("minOccurs") ; min) {
	res.minOccurs = integer(*min, "minOccurs");
      }
      if(std::optional<std::string_view> max = element.attribute("maxOccurs") ; max) {
	res.maxOccurs = (trim(*max) == "unbounded") ? std::nullopt : std::optional<std::size_t>(integer(*max, "maxOccurs"));
      }
      if(res.maxOccurs && *res.maxOccurs < res.minOccurs) {
	fail("maxOccurs is lower than minOccurs");
      }
      if(std::optional<std::string_view> ref = element.attribute("ref") ; ref) {
	for(std::string_view name : {"name", "type", "nillable", "default", "fixed", "form", "block"}) {
	  if(element.attribute(name)) {
	    fail("attribute '" + std::string(name) + "' is not allowed with ref");
	  }
	}
	res.ref = qname(*ref);
	for(const DomElement* child : children(element)) {
	  if(child->local() != "annotation") {
	    unsupported(*child);
	  }
	  append(res.documentation, documentation(*child));
	}
	return res;
      }
      res.name = required(element, "name");
      res.qualified = form(element, "form", _elementQualified);
      res.nillable = boolean(element, "nillable", false);
      values(element, res.defaultValue, res.fixed);
      declarationContent(element, res.type, res.documentation, true);
      return res;
    }

    Attribute
    attribute(const DomElement& element, bool global) {
      if(global) {
	checkAttributes(element, {"name", "type", "default", "fixed", "id"});
      } else {
	checkAttributes(element, {"name", "ref", "type", "use", "default", "fixed", "form", "id"});
      }
      Attribute res;
      if(std::optional<std::string_view> use = element.attribute("use") ; use) {
	const std::string_view value = trim(*use);
	if(value == "prohibited") {
	  fail("prohibited attributes are not supported");
	} else if(value != "optional" && value != "required") {
	  fail("invalid use '" + std::string(value) + "'");
	}
	res.required = value == "required";
      }
      values(element, res.defaultValue, res.fixed);
      if(std::optional<std::string_view> ref = element.attribute("ref") ; ref) {
	for(std::string_view name : {"name", "type", "form"}) {
	  if(element.attribute(name)) {
	    fail("attribute '" + std::string(name) + "' is not allowed with ref");
	  }
	}
	res.ref = qname(*ref);
	for(const DomElement* child : children(element)) {
	  if(child->local() != "annotation") {
	    unsupported(*child);
	  }
	  append(res.documentation, documentation(*child));
	}
	return res;
      }
      res.name = required(element, "name");
      res.qualified = global || form(element, "form", _attributeQualified);
      declarationContent(element, res.type, res.documentation, false);
      return res;
    }

    void
    sequence(const DomElement& element, std::vector<Element>& elements) {
      checkAttributes(element, {"minOccurs", "maxOccurs", "id"});
      for(std::string_view name : {"minOccurs", "maxOccurs"}) {
	if(std::optional<std::string_view> value = element.attribute(name) ; value && trim(*value) != "1") {
	  fail("sequences occur once");
	}
      }
      for(const DomElement* child : children(element)) {
	Scope scope(*this, *child);
	if(child->local() == "element") {
	  elements.push_back(localElement(*child));
	} else if(child->local() == "sequence") {
	  sequence(*child, elements);
	} else if(child->local() != "annotation") {
	  unsupported(*child);
	}
      }
    }

    /*! Extension of a simple or complex content */
    void
    extension(const DomElement& content, ComplexType& type, bool simple) {
      checkAttributes(content, simple ? std::initializer_list<std::string_view>{"id"}
		      : std::initializer_list<std::string_view>{"id", "mixed"});
      if(boolean(content, "mixed", false)) {
	fail("mixed content is not supported");
      }
      bool found = false;
      for(const DomElement* child : children(content)) {
	Scope scope(*this, *child);
	if(child->local() == "annotation") {
	  continue;
	}
	if(child->local() != "extension" || found) {
	  unsupported(*child);
	}
	found = true;
	checkAttributes(*child, {"base", "id"});
	type.base = qname(required(*child, "base"));
	for(const DomElement* item : children(*child)) {
	  Scope itemScope(*this, *item);
	  if(item->local() == "attribute") {
	    type.attributes.push_back(attribute(*item, false));
	  } else if(item->local() == "sequence" && !simple && type.sequence.empty() && type.attributes.empty()) {
	    sequence(*item, type.sequence);
	  } else if(item->local() != "annotation") {
	    unsupported(*item);
	  }
	}
      }
      if(!found) {
	fail("extension expected");
      }
    }

    ComplexType
    complexType(const DomElement& element, bool named) {
      checkAttributes(element, named ? std::initializer_list<std::string_view>{"name", "mixed", "abstract", "block",
									       "final", "id"}
		      : std::initializer_list<std::string_view>{"mixed", "id"});
      if(boolean(element, "mixed", false) || boolean(element, "abstract", false)) {
	fail("mixed content and abstract types are not supported");
      }
      ComplexType res;
      if(named) {
	res.name = required(element, "name");
      }
      bool content = false;
      for(const DomElement* child : children(element)) {
	Scope scope(*this, *child);
	const std::string& local = child->local();
	if(local == "annotation") {
	  append(res.documentation, documentation(*child));
	} else if((local == "simpleContent" || local == "complexContent") && !content) {
	  content = true;
	  res.simpleContent = local == "simpleContent";
	  extension(*child, res, res.simpleContent);
	} else if(local == "sequence" && !content) {
	  content = true;
	  sequence(*child, res.sequence);
	} else if(local == "attribute" && (!content || res.base.empty())) {
	  content = true;
	  res.attributes.push_back(attribute(*child, false));
	} else {
	  unsupported(*child);
	}
      }
      return res;
    }

    void
    facet(const DomElement& element, Facets& facets) {
      checkAttributes(element, {"value", "fixed", "id"});
      const std::string value = required(element, "value");
      const std::string& local = element.local();
      const auto size = [this, &value, &local](std::optional<std::size_t>& facet) {
	if(facet) {
	  fail(local + " is defined twice");
	}
	facet = integer(value, local);
      };
      const auto bound = [this, &value, &local](std::optional<std::string>& facet) {
	if(facet) {
	  fail(local + " is defined twice");
	}
	facet = value;
      };
      if(local == "length") {
	size(facets.length);
      } else if(local == "minLength") {
	size(facets.minLength);
      } else if(local == "maxLength") {
	size(facets.maxLength);
      } else if(local == "totalDigits") {
	size(facets.totalDigits);
      } else if(local == "fractionDigits") {
	size(facets.fractionDigits);
      } else if(local == "pattern") {
	facets.patterns.push_back(value);
      } else if(local == "enumeration") {
	facets.enumeration.push_back(value);
      } else if(local == "minInclusive") {
	bound(facets.minInclusive);
      } else if(local == "maxInclusive") {
	bound(facets.maxInclusive);
      } else if(local == "minExclusive") {
	bound(facets.minExclusive);
      } else if(local == "maxExclusive") {
	bound(facets.maxExclusive);
      } else if(local == "whiteSpace") {
	if(facets.whiteSpace) {
	  fail("whiteSpace is defined twice");
	}
	const std::string_view mode = trim(value);
	if(mode == "preserve") {
	  facets.whiteSpace = WhiteSpace::PRESERVE;
	} else if(mode == "replace") {
	  facets.whiteSpace = WhiteSpace::REPLACE;
	} else if(mode == "collapse") {
	  facets.whiteSpace = WhiteSpace::COLLAPSE;
	} else {
	  fail("invalid whiteSpace '" + value + "'");
	}
      } else {
	unsupported(element);
      }
    }

    /*! Item type of a list, or base type of a restriction: attribute or anonymous type */
    TypeRef
    simpleBase(const DomElement& element, std::string_view attribute, std::vector<const DomElement*>& others) {
      TypeRef res;
      if(std::optional<std::string_view> name = element.attribute(attribute) ; name) {
	res.name = qname(*name);
      }
      for(const DomElement* child : children(element)) {
	if(child->local() == "annotation") {
	  continue;
	}
	if(child->local() == "simpleType" && res.empty() && others.empty()) {
	  Scope scope(*this, *child);
	  res.simple = std::make_shared<SimpleType>(simpleType(*child, false));
	} else {
	  others.push_back(child);
	}
      }
      if(res.empty()) {
	fail("base type expected");
      }
      return res;
    }

    SimpleType
    simpleType(const DomElement& element, bool named) {
      checkAttributes(element, named ? std::initializer_list<std::string_view>{"name", "final", "id"}
		      : std::initializer_list<std::string_view>{"id"});
      SimpleType res;
      if(named) {
	res.name = required(element, "name");
      }
      bool content = false;
      for(const DomElement* child : children(element)) {
	Scope scope(*this, *child);
	const std::string& local = child->local();
	if(local == "annotation") {
	  append(res.documentation, documentation(*child));
	} else if(local == "restriction" && !content) {
	  content = true;
	  checkAttributes(*child, {"base", "id"});
	  std::vector<const DomElement*> facets;
	  res.base = simpleBase(*child, "base", facets);
	  for(const DomElement* facet : facets) {
	    Scope facetScope(*this, *facet);
	    this->facet(*facet, res.facets);
	  }
	  // Restriction of an anonymous list: list with facets
	  if(res.base.simple && res.base.simple->list && res.base.simple->facets.empty()
	     && res.base.simple->documentation.empty()) {
	    const std::shared_ptr<SimpleType> list = res.base.simple;
	    res.list = true;
	    res.base = list->base;
	  }
	} else if(local == "list" && !content) {
	  content = true;
	  checkAttributes(*child, {"itemType", "id"});
	  std::vector<const DomElement*> others;
	  res.base = simpleBase(*child, "itemType", others);
	  if(!others.empty()) {
	    unsupported(*others.front());
	  }
	  res.list = true;
	} else {
	  unsupported(*child);
	}
      }
      if(!content) {
	fail("restriction or list expected");
      }
      return res;
    }
    // Components -

  };

}

anch::xml::xsd::Resolver
anch::xml::xsd::fileResolver() {
  return [](std::string_view location, std::string_view base) -> Source {
    if(location.find("://") != std::string_view::npos) {
      throw SchemaError(std::string(base), "schema '" + std::string(location) + "' is not a local file");
    }
    std::filesystem::path path(location);
    if(path.is_relative()) {
      path = std::filesystem::path(base).parent_path() / path;
    }
    path = path.lexically_normal();
    auto input = std::make_unique<std::ifstream>(path, std::ios::binary);
    if(!*input) {
      return Source{path.string(), nullptr};
    }
    return Source{path.string(), std::move(input)};
  };
}

SchemaSet
anch::xml::xsd::parse(std::istream& input, std::string_view location, const Resolver& resolver,
		      const anch::xml::MappingOptions& options) {
  SchemaSet set;
  Context context{set, resolver, options, {}};
  if(!location.empty()) {
    context.loaded.insert(std::string(location));
  }
  DocumentReader(context, std::string(location), std::string(location)).read(input, std::nullopt);
  return set;
}

SchemaSet
anch::xml::xsd::load(const std::string& path, const anch::xml::MappingOptions& options) {
  const std::string normalized = std::filesystem::path(path).lexically_normal().string();
  std::ifstream input(normalized, std::ios::binary);
  if(!input) {
    throw SchemaError(path, "schema file is not found");
  }
  return anch::xml::xsd::parse(input, normalized, anch::xml::xsd::fileResolver(), options);
}

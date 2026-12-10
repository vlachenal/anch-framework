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
#include "xsd/generator.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>

using anch::xsd::Attribute;
using anch::xsd::ComplexType;
using anch::xsd::Descriptions;
using anch::xsd::Element;
using anch::xsd::FieldDescription;
using anch::xsd::FieldKind;
using anch::xsd::ObjectDescription;
using anch::xsd::QName;
using anch::xsd::Schema;
using anch::xsd::SimpleType;
using anch::xsd::TypeRef;
using anch::xsd::ValueDescription;
using anch::xsd::ValueKind;

namespace {

  /*!
   * Name of a type from its path ( \c /pet/owner gives \c pet.owner )
   *
   * \param path the path
   *
   * \return the name
   */
  std::string
  typeName(std::string_view path) {
    std::string name;
    for(const char c : path) {
      if(c == '/') {
	if(!name.empty()) {
	  name += '.';
	}
      } else if((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_'
		|| c == '.' || (static_cast<unsigned char>(c) & 0x80) != 0) {
	name += c;
      } else {
	name += '_';
      }
    }
    if(name.empty() || (name[0] >= '0' && name[0] <= '9') || name[0] == '-' || name[0] == '.') {
      name.insert(0, "_");
    }
    return name;
  }

  /*!
   * \brief Schemas generator from descriptions
   */
  class Generator {

    // Attributes +
  private:
    /*! Descriptions */
    const Descriptions& _descriptions;

    /*! Generated schemas and warnings */
    anch::xsd::Generated _generated;

    /*! Named complex types generated (or being generated): namespace, name -> object key */
    std::map<std::pair<std::string, std::string>, std::string> _named;

    /*! Anonymous complex types being generated: namespace, object key */
    std::set<std::pair<std::string, std::string>> _building;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Generator constructor
     * \param descriptions the descriptions
     */
    explicit Generator(const Descriptions& descriptions): _descriptions(descriptions) {
      // Nothing to do
    }
    // Constructors -

    // Methods +
  public:
    /*!
     * Generated schemas getter
     * \return the schemas
     */
    anch::xsd::Generated&
    generated() noexcept {
      return _generated;
    }

    /*!
     * Generate the global element of a root object
     * \param key the object key
     */
    void root(const std::string& key);

    /*!
     * Set the schemas locations and their imports ones
     * \param options the options
     */
    void locate(const anch::xsd::GenerationOptions& options);

  private:
    /*!
     * Object description
     * \param key the object key
     * \return the description
     */
    const ObjectDescription& object(const std::string& key) const;

    /*!
     * Type of a value
     * \param value the value
     * \param uri the element namespace
     * \param schemaUri the namespace of the schema where the type is defined
     * \param path the path (warnings and names)
     * \param notes the constraints which are not expressed
     * \return the type
     */
    TypeRef typeOf(const ValueDescription& value, const std::string& uri, const std::string& schemaUri,
		   const std::string& path, std::vector<std::string>& notes);

    /*!
     * Complex type of an object
     * \param key the object key
     * \param uri the element namespace
     * \param schemaUri the namespace of the schema where the element is declared
     * \param path the path
     * \return the type
     */
    TypeRef complexTypeOf(const std::string& key, const std::string& uri, const std::string& schemaUri,
			  const std::string& path);

    /*!
     * Fill a complex type with the fields of an object
     * \param object the object
     * \param type the type
     * \param uri the namespace of the elements of the type
     * \param schemaUri the namespace of the schema where the type is defined
     * \param path the path of the type
     */
    void fill(const ObjectDescription& object, ComplexType& type, const std::string& uri,
	      const std::string& schemaUri, const std::string& path);

    /*!
     * Add a field to a type
     * \param field the field
     * \param type the type
     * \param typeUri the namespace of the elements of the type
     * \param typeSchemaUri the namespace of the schema where the type is defined
     * \param typePath the path of the type
     */
    void add(const FieldDescription& field, ComplexType& type, const std::string& typeUri,
	     const std::string& typeSchemaUri, const std::string& typePath);

    /*!
     * Add an element to the sequence: local element in the schema namespace or without namespace, reference to a
     * global element otherwise
     * \param type the type
     * \param schemaUri the namespace of the schema where the type is defined
     * \param element the declaration (name, occurrences, type)
     * \param uri the element namespace
     */
    void place(ComplexType& type, const std::string& schemaUri, Element element, const std::string& uri);

    /*!
     * Import a schema in another one
     * \param from the importing schema namespace
     * \param uri the imported namespace
     */
    void addImport(const std::string& from, const std::string& uri);

    /*!
     * Declare a global element (once)
     * \param uri the namespace
     * \param element the declaration
     * \throw std::logic_error element declared differently
     */
    void addElement(const std::string& uri, const Element& element);

    /*!
     * Declare a global attribute (once)
     * \param uri the namespace
     * \param attribute the declaration
     * \throw std::logic_error attribute declared differently
     */
    void addAttribute(const std::string& uri, const Attribute& attribute);

    /*!
     * Name a simple type (simple content base): built-in types are kept, anonymous types are declared in the schema
     * \param type the type
     * \param uri the schema namespace
     * \param name the wanted name
     * \return the type name
     */
    QName nameSimpleType(const TypeRef& type, const std::string& uri, const std::string& name);

    /*!
     * Add a warning
     * \param path the path
     * \param notes the constraints which are not facets
     * \return the documentation of the notes
     */
    std::string warn(const std::string& path, const std::vector<std::string>& notes);
    // Methods -

  };

  // Generator +
  void
  Generator::root(const std::string& key) {
    const ObjectDescription& description = object(key);
    if(!description.element) {
      throw std::logic_error("root object '" + key + "' has no element");
    }
    const std::string& uri = description.element->ns;
    Element element;
    element.name = description.element->name;
    element.type = complexTypeOf(key, uri, uri, "/" + element.name);
    addElement(uri, element);
  }

  const ObjectDescription&
  Generator::object(const std::string& key) const {
    auto iter = _descriptions.objects.find(key);
    if(iter == _descriptions.objects.end()) {
      throw std::logic_error("unknown object '" + key + "'");
    }
    return iter->second;
  }

  TypeRef
  Generator::typeOf(const ValueDescription& value, const std::string& uri, const std::string& schemaUri,
		    const std::string& path, std::vector<std::string>& notes) {
    notes.insert(notes.end(), value.notes.begin(), value.notes.end());
    switch(value.kind) {
    case ValueKind::SCALAR:
      notes.insert(notes.end(), value.simple.notes.begin(), value.simple.notes.end());
      return value.simple.build();
    case ValueKind::OBJECT:
      return complexTypeOf(value.object, uri, schemaUri, path);
    case ValueKind::MAP:
      break;
    }
    if(!value.entries) {
      throw std::logic_error(path + ": map without entries value");
    }
    Element entry;
    entry.name = "entry";
    entry.qualified = (uri == schemaUri);
    entry.minOccurs = value.minEntries;
    entry.maxOccurs = value.maxEntries;
    Element mapped;
    mapped.name = "value";
    mapped.qualified = entry.qualified;
    mapped.nillable = value.entries->nillable;
    std::vector<std::string> valueNotes;
    mapped.type = typeOf(*value.entries, uri, schemaUri, path + "/entry/value", valueNotes);
    mapped.documentation = warn(path + "/entry/value", valueNotes);
    Element key;
    key.name = "key";
    key.qualified = entry.qualified;
    key.type.name = QName{std::string(anch::xsd::XS_URI), "string"};
    auto entryType = std::make_shared<ComplexType>();
    entryType->sequence = {std::move(key), std::move(mapped)};
    entry.type.complex = std::move(entryType);
    auto mapType = std::make_shared<ComplexType>();
    mapType->sequence.push_back(std::move(entry));
    TypeRef res;
    res.complex = std::move(mapType);
    return res;
  }

  TypeRef
  Generator::complexTypeOf(const std::string& key, const std::string& uri, const std::string& schemaUri,
			   const std::string& path) {
    const ObjectDescription& description = object(key);
    if(description.element && description.element->ns == uri) {
      // Named type in the namespace of its element +
      TypeRef res;
      res.name = QName{uri, description.element->name};
      addImport(schemaUri, uri);
      const auto named = std::make_pair(uri, res.name.local);
      auto iter = _named.find(named);
      if(iter != _named.end()) {
	if(iter->second != key) {
	  throw std::logic_error("two XML types are named '" + res.name.local + "' in namespace '" + uri + "'");
	}
	return res;
      }
      _named.emplace(named, key);
      ComplexType type;
      type.name = res.name.local;
      fill(description, type, uri, uri, "/" + type.name);
      _generated.schemas.schema(uri).complexTypes.push_back(std::move(type));
      return res;
      // Named type in the namespace of its element -
    }
    // Anonymous type +
    const auto building = std::make_pair(uri, key);
    if(_building.contains(building)) {
      throw std::logic_error(path + ": recursive XML type without anch::xml::Element in namespace '" + uri + "'");
    }
    _building.insert(building);
    auto type = std::make_shared<ComplexType>();
    try {
      fill(description, *type, uri, schemaUri, path);
    } catch(...) {
      _building.erase(building);
      throw;
    }
    _building.erase(building);
    TypeRef res;
    res.complex = std::move(type);
    return res;
    // Anonymous type -
  }

  void
  Generator::fill(const ObjectDescription& object, ComplexType& type, const std::string& uri,
		  const std::string& schemaUri, const std::string& path) {
    for(const FieldDescription& field : object.fields) {
      add(field, type, uri, schemaUri, path);
    }
  }

  void
  Generator::add(const FieldDescription& field, ComplexType& type, const std::string& typeUri,
		 const std::string& typeSchemaUri, const std::string& typePath) {
    const std::string& name = field.name;
    std::vector<std::string> notes = field.notes;

    if(field.kind != FieldKind::ELEMENT) {
      // Attribute or text +
      const bool attribute = field.kind == FieldKind::ATTRIBUTE;
      if(field.collection || field.value.kind != ValueKind::SCALAR) {
	throw std::logic_error(typePath + ": XML attributes and texts are scalars");
      }
      const std::string path = typePath + (attribute ? "/@" + name : std::string("/text()"));
      notes.insert(notes.end(), field.value.simple.notes.begin(), field.value.simple.notes.end());
      TypeRef simple = field.value.simple.build();
      const std::string documentation = warn(path, notes);
      if(attribute) {
	const std::string uri = field.ns.value_or(std::string());
	Attribute declaration;
	declaration.required = field.required;
	if(uri.empty() || uri == typeSchemaUri) {
	  declaration.name = name;
	  declaration.qualified = !uri.empty();
	  declaration.type = std::move(simple);
	  declaration.documentation = documentation;
	} else {
	  Attribute global;
	  global.name = name;
	  global.qualified = true;
	  global.type = std::move(simple);
	  global.documentation = documentation;
	  addAttribute(uri, global);
	  addImport(typeSchemaUri, uri);
	  declaration.ref = QName{uri, name};
	}
	type.attributes.push_back(std::move(declaration));
      } else {
	type.simpleContent = true;
	type.base = nameSimpleType(simple, typeSchemaUri, typeName(typePath) + ".text");
	if(!documentation.empty()) {
	  type.documentation += (type.documentation.empty() ? "" : "\n") + documentation;
	}
      }
      if(type.simpleContent && !type.sequence.empty()) {
	throw std::logic_error(typePath + ": XML type with a text field and element fields");
      }
      return;
      // Attribute or text -
    }

    const std::string uri = field.ns.value_or(typeUri);
    const std::string schemaUri = (uri.empty() || uri == typeSchemaUri) ? typeSchemaUri : uri;
    if(field.collection) {
      // Collection: repeated elements, or items in a wrapper +
      const std::string& wrapper = field.wrapper;
      const std::string path = typePath + "/" + (wrapper.empty() ? name : wrapper);
      const std::string itemPath = wrapper.empty() ? path : path + "/" + name;
      std::vector<std::string> itemNotes;
      Element item;
      item.name = name;
      item.nillable = field.value.nillable;
      item.type = typeOf(field.value, uri, schemaUri, itemPath, itemNotes);
      if(wrapper.empty()) {
	item.minOccurs = std::max<std::size_t>(field.required ? 1 : 0, field.minItems);
	item.maxOccurs = field.maxItems;
	notes.insert(notes.end(), itemNotes.begin(), itemNotes.end());
	item.documentation = warn(path, notes);
	place(type, typeSchemaUri, std::move(item), uri);
      } else {
	item.qualified = (uri == schemaUri);
	item.minOccurs = field.minItems;
	item.maxOccurs = field.maxItems;
	item.documentation = warn(itemPath, itemNotes);
	auto content = std::make_shared<ComplexType>();
	content->sequence.push_back(std::move(item));
	Element element;
	element.name = wrapper;
	element.minOccurs = field.required ? 1 : 0;
	element.type.complex = std::move(content);
	element.documentation = warn(path, notes);
	place(type, typeSchemaUri, std::move(element), uri);
      }
      // Collection: repeated elements, or items in a wrapper -

    } else {
      // Element: scalar, object or map +
      const std::string path = typePath + "/" + name;
      Element element;
      element.name = name;
      element.minOccurs = field.required ? 1 : 0;
      element.nillable = field.value.nillable;
      element.type = typeOf(field.value, uri, schemaUri, path, notes);
      element.documentation = warn(path, notes);
      place(type, typeSchemaUri, std::move(element), uri);
      // Element: scalar, object or map -
    }
    if(type.simpleContent) {
      throw std::logic_error(typePath + ": XML type with a text field and element fields");
    }
  }

  void
  Generator::place(ComplexType& type, const std::string& schemaUri, Element element, const std::string& uri) {
    if(uri == schemaUri || uri.empty()) {
      element.qualified = (uri == schemaUri);
      type.sequence.push_back(std::move(element));
      return;
    }
    Element reference;
    reference.ref = QName{uri, element.name};
    reference.minOccurs = element.minOccurs;
    reference.maxOccurs = element.maxOccurs;
    element.qualified = true;
    element.minOccurs = 1;
    element.maxOccurs = 1;
    addElement(uri, element);
    addImport(schemaUri, uri);
    type.sequence.push_back(std::move(reference));
  }

  void
  Generator::addImport(const std::string& from, const std::string& uri) {
    _generated.schemas.schema(uri);
    if(from == uri) {
      return;
    }
    Schema& schema = _generated.schemas.schema(from);
    for(const anch::xsd::Import& import : schema.imports) {
      if(import.uri == uri) {
	return;
      }
    }
    schema.imports.push_back(anch::xsd::Import{uri, {}});
  }

  void
  Generator::addElement(const std::string& uri, const Element& element) {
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
  Generator::addAttribute(const std::string& uri, const Attribute& attribute) {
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
  Generator::nameSimpleType(const TypeRef& type, const std::string& uri, const std::string& name) {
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
      for(const ComplexType& declared : schema.complexTypes) {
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
  Generator::warn(const std::string& path, const std::vector<std::string>& notes) {
    std::string documentation;
    for(const std::string& note : notes) {
      _generated.warnings.push_back(path + ": " + note + " is not expressed by the schema");
      documentation += (documentation.empty() ? "" : "\n") + note;
    }
    return documentation;
  }

  void
  Generator::locate(const anch::xsd::GenerationOptions& options) {
    const auto location = [&options](std::string_view uri) {
      return options.location ? options.location(uri) : anch::xsd::defaultLocation(uri);
    };
    std::vector<std::string> uris;
    for(const auto& [uri, schema] : _generated.schemas.schemas()) {
      uris.push_back(uri);
    }
    for(const std::string& uri : uris) {
      Schema& schema = _generated.schemas.schema(uri);
      schema.location = location(uri);
      for(anch::xsd::Import& import : schema.imports) {
	import.location = location(import.uri);
      }
    }
  }
  // Generator -

}

std::string
anch::xsd::defaultLocation(std::string_view uri) {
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

anch::xsd::Generated
anch::xsd::generate(const Descriptions& descriptions, const anch::xsd::GenerationOptions& options) {
  Generator generator(descriptions);
  for(const std::string& key : descriptions.roots) {
    generator.root(key);
  }
  generator.locate(options);
  return std::move(generator.generated());
}

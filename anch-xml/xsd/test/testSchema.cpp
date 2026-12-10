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

#include <array>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <string_view>
#include <map>
#include <sstream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::xsd::QName;

// Model +
enum class Status { AVAILABLE, SOLD };

template<>
struct anch::ScalarMapping<Status> {
  static constexpr std::array values{
    anch::ScalarValue<Status>{Status::AVAILABLE, "available"},
    anch::ScalarValue<Status>{Status::SOLD, "sold"}
  };
};

struct Price {
  std::string currency;
  double amount = 0;
};

template<>
struct anch::Mapping<Price> {
  static void
  registerObject(anch::ObjectMapper<Price> auto& mapper) {
    mapper
      .registerField("currency", &Price::currency, anch::xml::attribute, anch::val::required, anch::val::length(3))
      .registerField("amount", &Price::amount, anch::xml::text, anch::val::minimum(0))
      ;
  }
};

struct Owner {
  std::string name;
  std::optional<std::string> email;
};

template<>
struct anch::Mapping<Owner> {
  static void
  registerObject(anch::ObjectMapper<Owner> auto& mapper) {
    mapper
      .registerField("name", &Owner::name, anch::val::required)
      .registerField("email", &Owner::email, anch::val::format("email"))
      ;
  }
};

struct Pet {
  int64_t id = 0;
  Status status = Status::AVAILABLE;
  std::string name;
  std::optional<int> age;
  std::vector<std::string> tags;
  std::vector<std::string> photos;
  std::optional<Owner> owner;
  Price price;
  std::map<std::string, std::string> attributes;
  std::string note;
  std::shared_ptr<Pet> parent;
};

template<>
struct anch::Mapping<Pet> {
  static void
  registerObject(anch::ObjectMapper<Pet> auto& mapper) {
    mapper
      .registerField("id", &Pet::id, anch::xml::attribute, anch::val::required)
      .registerField("status", &Pet::status, anch::xml::attribute)
      .registerField("name", &Pet::name, anch::val::required, anch::val::minLength(1), anch::val::maxLength(20),
		     anch::val::pattern("^[A-Z]"))
      .registerField("age", &Pet::age, anch::val::minimum(0), anch::val::exclusiveMaximum(50))
      .registerField("tag", &Pet::tags, anch::val::maxItems(3), anch::val::items(anch::val::maxLength(5)))
      .registerField("photo", &Pet::photos, anch::xml::wrapped("photos"),
		     anch::val::items(anch::val::xsdPattern("[a-z]+\\.png")))
      .registerField("owner", &Pet::owner)
      .registerField("price", &Pet::price)
      .registerField("attributes", &Pet::attributes, anch::val::maxProperties(10))
      .registerField("note", &Pet::note, anch::xml::ns("urn:notes"), anch::xml::collapse)
      .registerField("parent", &Pet::parent)
      ;
  }
};

template<>
struct anch::xml::Element<Pet> {
  static constexpr std::string_view name = "pet";
  static constexpr std::string_view ns = "urn:pets";
};
// Model -

// Described book: same schema as the hand-written descriptions +
struct Publisher {
  std::string name;
};

template<>
struct anch::Mapping<Publisher> {
  static void
  registerObject(anch::ObjectMapper<Publisher> auto& mapper) {
    mapper
      .registerField("name", &Publisher::name, anch::val::required, anch::val::custom<std::string>([](const std::string&) {
	return true;
      }, "known"))
      ;
  }
};

struct Book {
  std::string isbn;
  std::string title;
  std::vector<std::string> authors;
  std::optional<double> price;
  std::optional<Publisher> publisher;
  std::map<std::string, int> labels;
};

template<>
struct anch::Mapping<Book> {
  static void
  registerObject(anch::ObjectMapper<Book> auto& mapper) {
    mapper
      .registerField("isbn", &Book::isbn, anch::xml::attribute, anch::val::required, anch::val::xsdPattern("[0-9]{13}"))
      .registerField("title", &Book::title, anch::val::required, anch::val::maxLength(100))
      .registerField("authors", &Book::authors, anch::xml::wrapped("authors"), anch::xml::name("author"), anch::val::maxItems(3))
      .registerField("price", &Book::price, anch::val::exclusiveMinimum(0.0))
      .registerField("publisher", &Book::publisher)
      .registerField("labels", &Book::labels, anch::val::maxProperties(5), anch::val::items(anch::val::minimum(1)))
      ;
  }
};

template<>
struct anch::xml::Element<Book> {
  static constexpr std::string_view name = "book";
  static constexpr std::string_view ns = "urn:books";
};
// Described book: same schema as the hand-written descriptions -


// Other models +
// Getters and setters, roots without namespace, named type of another namespace
struct Counter {
  int value = 0;
  int doubled() const { return value * 2; }
};

template<>
struct anch::Mapping<Counter> {
  static void
  registerObject(anch::ObjectMapper<Counter> auto& mapper) {
    mapper
      .registerField("value", &Counter::value, anch::val::required)
      .registerField("doubled", std::function<int(const Counter&)>(&Counter::doubled), anch::val::required)
      .registerField("input", std::function<void(Counter&, const int&)>([](Counter&, const int&) {}))
      .registerField("owner", std::function<Owner(const Counter&)>([](const Counter&) { return Owner(); }),
		     std::function<void(Counter&, const Owner&)>([](Counter&, const Owner&) {}),
		     anch::xml::ns("urn:owners"))
      ;
  }
};

template<>
struct anch::xml::Element<Counter> {
  static constexpr std::string_view name = "counter";
};

template<>
struct anch::xml::Element<Owner> {
  static constexpr std::string_view name = "owner";
  static constexpr std::string_view ns = "urn:owners";
};

// Recursive type without element
struct Node {
  std::string label;
  std::vector<Node> children;
};

template<>
struct anch::Mapping<Node> {
  static void
  registerObject(anch::ObjectMapper<Node> auto& mapper) {
    mapper
      .registerField("label", &Node::label)
      .registerField("child", &Node::children)
      ;
  }
};

struct Tree {
  Node root;
};

template<>
struct anch::Mapping<Tree> {
  static void
  registerObject(anch::ObjectMapper<Tree> auto& mapper) {
    mapper.registerField("root", &Tree::root);
  }
};

template<>
struct anch::xml::Element<Tree> {
  static constexpr std::string_view name = "tree";
};

// Global elements of a namespace declared twice differently
struct Conflict {
  std::string first;
  int second = 0;
};

template<>
struct anch::Mapping<Conflict> {
  static void
  registerObject(anch::ObjectMapper<Conflict> auto& mapper) {
    mapper
      .registerField("note", &Conflict::first, anch::xml::ns("urn:notes"))
      .registerField("other", &Conflict::second, anch::xml::ns("urn:notes"))
      ;
  }
};

template<>
struct anch::xml::Element<Conflict> {
  static constexpr std::string_view name = "conflict";
};
// Other models -

namespace {

  const anch::xsd::Element&
  child(const anch::xsd::ComplexType& type, std::string_view name) {
    for(const anch::xsd::Element& element : type.sequence) {
      if(element.name == name || element.ref.local == name) {
	return element;
      }
    }
    throw std::invalid_argument("no element " + std::string(name));
  }

  const anch::xsd::Attribute&
  attribute(const anch::xsd::ComplexType& type, std::string_view name) {
    for(const anch::xsd::Attribute& attribute : type.attributes) {
      if(attribute.name == name || attribute.ref.local == name) {
	return attribute;
      }
    }
    throw std::invalid_argument("no attribute " + std::string(name));
  }

  QName
  xs(std::string_view local) {
    return QName{std::string(anch::xsd::XS_URI), std::string(local)};
  }

  template<typename F>
  bool
  logicError(F&& function, std::string_view expected) {
    try {
      function();
    } catch(const std::logic_error& error) {
      return std::string_view(error.what()).find(expected) != std::string_view::npos;
    }
    return false;
  }

}

void
testGenerate() {
  const anch::xsd::Generated generated = anch::xsd::generate<Pet>();
  const anch::xsd::SchemaSet& set = generated.schemas;
  anch::ut::assertThat(set.schemas().size() == 2 && set.find("urn:pets") != nullptr && set.find("urn:notes") != nullptr,
		       "Two schemas expected");
  const anch::xsd::Schema& pets = *set.find("urn:pets");
  anch::ut::assertThat(pets.location == "urn_pets.xsd" && pets.imports.size() == 1 && pets.imports[0].uri == "urn:notes"
		       && pets.imports[0].location == "urn_notes.xsd", "Imports");
  // Root element and named type
  const anch::xsd::Element* root = set.element(QName{"urn:pets", "pet"});
  anch::ut::assertThat(root != nullptr && root->type.name == QName{"urn:pets", "pet"}, "Root element");
  const anch::xsd::ComplexType* pet = set.complexType(QName{"urn:pets", "pet"});
  anch::ut::assertThat(pet != nullptr && pet->sequence.size() == 9 && pet->attributes.size() == 2, "Pet type");
  // Attributes
  const anch::xsd::Attribute& id = attribute(*pet, "id");
  anch::ut::assertThat(id.required && !id.qualified && id.type.name == xs("long"), "id attribute");
  const anch::xsd::Attribute& status = attribute(*pet, "status");
  anch::ut::assertThat(!status.required && status.type.simple && status.type.simple->base.name == xs("token")
		       && status.type.simple->facets.enumeration == std::vector<std::string>{"available", "sold"},
		       "status attribute");
  // Scalars and facets
  const anch::xsd::Element& name = child(*pet, "name");
  anch::ut::assertThat(name.minOccurs == 1 && name.maxOccurs == 1 && !name.nillable && name.type.simple
		       && name.type.simple->facets.minLength == 1 && name.type.simple->facets.maxLength == 20
		       && name.type.simple->facets.patterns.empty()
		       && name.documentation == "pattern (ECMAScript) '^[A-Z]'", "name element");
  const anch::xsd::Element& age = child(*pet, "age");
  anch::ut::assertThat(age.minOccurs == 0 && age.nillable && age.type.simple->base.name == xs("int")
		       && age.type.simple->facets.minInclusive == "0" && age.type.simple->facets.maxExclusive == "50",
		       "age element");
  // Collections
  const anch::xsd::Element& tag = child(*pet, "tag");
  anch::ut::assertThat(tag.minOccurs == 0 && tag.maxOccurs == 3 && tag.type.simple->facets.maxLength == 5, "tag element");
  const anch::xsd::Element& photos = child(*pet, "photos");
  anch::ut::assertThat(photos.minOccurs == 0 && photos.maxOccurs == 1 && photos.type.complex
		       && photos.type.complex->sequence.size() == 1 && photos.type.complex->sequence[0].name == "photo"
		       && !photos.type.complex->sequence[0].maxOccurs
		       && photos.type.complex->sequence[0].type.simple->facets.patterns
		       == std::vector<std::string>{"[a-z]+\\.png"}, "photos element");
  // Objects, maps, texts
  const anch::xsd::Element& owner = child(*pet, "owner");
  anch::ut::assertThat(owner.nillable && owner.type.complex && child(*owner.type.complex, "email").nillable,
		       "owner element (anonymous: Owner element is in another namespace)");
  const anch::xsd::Element& price = child(*pet, "price");
  anch::ut::assertThat(price.type.complex && price.type.complex->simpleContent
		       && price.type.complex->base == QName{"urn:pets", "pet.price.text"}
		       && set.simpleType(QName{"urn:pets", "pet.price.text"}) != nullptr
		       && set.simpleType(QName{"urn:pets", "pet.price.text"})->base.name == xs("double")
		       && attribute(*price.type.complex, "currency").type.simple->facets.length == 3, "price element");
  const anch::xsd::Element& entry = child(*child(*pet, "attributes").type.complex, "entry");
  anch::ut::assertThat(entry.minOccurs == 0 && entry.maxOccurs == 10 && entry.type.complex->sequence.size() == 2
		       && entry.type.complex->sequence[0].name == "key", "attributes map");
  // Other namespace: reference to a global element
  const anch::xsd::Element& note = child(*pet, "note");
  const anch::xsd::Element* global = set.element(QName{"urn:notes", "note"});
  anch::ut::assertThat(note.ref == QName{"urn:notes", "note"} && note.minOccurs == 0 && global != nullptr
		       && global->type.name == xs("token"), "note reference");
  // Recursion through the named type
  anch::ut::assertThat(child(*pet, "parent").type.name == QName{"urn:pets", "pet"}, "parent element");
  anch::ut::assertThat(generated.warnings == std::vector<std::string>{
      "/pet/name: pattern (ECMAScript) '^[A-Z]' is not expressed by the schema",
      "/pet/owner/email: format 'email' is not expressed by the schema"}, "Warnings: {}", generated.warnings.size());
}

void
testNamespaces() {
  anch::xsd::GenerationOptions options;
  options.location = [](std::string_view uri) { return uri.empty() ? std::string("main.xsd") : "owners.xsd"; };
  const anch::xsd::Generated generated = anch::xsd::generate<Counter, Pet>(options);
  const anch::xsd::SchemaSet& set = generated.schemas;
  anch::ut::assertThat(set.schemas().size() == 4, "4 schemas expected: {}", set.schemas().size());
  const anch::xsd::Schema& main = *set.find("");
  anch::ut::assertThat(main.location == "main.xsd" && main.imports.size() == 1 && main.imports[0].location == "owners.xsd",
		       "Main schema");
  // Fields read or written only are optional
  const anch::xsd::ComplexType& counter = *set.complexType(QName{"", "counter"});
  anch::ut::assertThat(child(counter, "value").minOccurs == 1 && child(counter, "doubled").minOccurs == 0
		       && child(counter, "input").minOccurs == 0, "Getters and setters");
  // Element of another namespace with the named type of this namespace
  anch::ut::assertThat(child(counter, "owner").ref == QName{"urn:owners", "owner"}
		       && set.element(QName{"urn:owners", "owner"})->type.name == QName{"urn:owners", "owner"}
		       && set.complexType(QName{"urn:owners", "owner"}) != nullptr, "Named type of another namespace");
  // Generated documents
  const std::string text = anch::xsd::write(main);
  anch::ut::assertThat(text == "<?xml version=\"1.0\" encoding=\"UTF-8\"?><xs:schema"
		       " xmlns:xs=\"http://www.w3.org/2001/XMLSchema\" xmlns:ns1=\"urn:owners\""
		       " elementFormDefault=\"qualified\" attributeFormDefault=\"unqualified\">"
		       "<xs:import namespace=\"urn:owners\" schemaLocation=\"owners.xsd\"/>"
		       "<xs:element name=\"counter\" type=\"counter\"/><xs:complexType name=\"counter\"><xs:sequence>"
		       "<xs:element name=\"value\" type=\"xs:int\"/>"
		       "<xs:element name=\"doubled\" type=\"xs:int\" minOccurs=\"0\"/>"
		       "<xs:element name=\"input\" type=\"xs:int\" minOccurs=\"0\"/>"
		       "<xs:element ref=\"ns1:owner\" minOccurs=\"0\"/></xs:sequence></xs:complexType></xs:schema>",
		       "Unexpected schema: {}", text);
}

void
testErrors() {
  anch::ut::assertTrue(logicError([]() { anch::xsd::generate<Tree>(); }, "/tree/root/child: recursive"),
		       "Recursive type without element");
  anch::ut::assertTrue(logicError([]() { anch::xsd::generate<Conflict, Pet>(); }, "'note' of namespace 'urn:notes'"),
		       "Global element declared twice differently");
  anch::xsd::Schema schema;
  schema.elements.push_back(anch::xsd::Element{"a", {}, true, {QName{"urn:unknown", "t"}, {}, {}}, 1, 1, false,
						    {}, {}, {}});
  bool raised = false;
  try {
    anch::xsd::write(schema);
  } catch(const anch::xsd::SchemaError& error) {
    raised = std::string_view(error.what()).find("'urn:unknown'") != std::string_view::npos;
  }
  anch::ut::assertTrue(raised, "Namespace not imported");
}


namespace {

  /*! Hand-written descriptions of the book */
  anch::xsd::Descriptions
  bookDescriptions() {
    using anch::xsd::FieldDescription;
    using anch::xsd::FieldKind;
    using anch::xsd::ValueKind;
    anch::xsd::Descriptions descriptions;
    anch::xsd::ObjectDescription& book = descriptions.objects["book"];
    book.element = anch::xsd::ElementDescription{"book", "urn:books"};
    FieldDescription isbn;
    isbn.name = "isbn";
    isbn.kind = FieldKind::ATTRIBUTE;
    isbn.required = true;
    isbn.value.simple.pattern("[0-9]{13}", true);
    book.fields.push_back(isbn);
    FieldDescription title;
    title.name = "title";
    title.required = true;
    title.value.simple.maxLength(100);
    book.fields.push_back(title);
    FieldDescription authors;
    authors.name = "author";
    authors.collection = true;
    authors.wrapper = "authors";
    authors.maxItems = 3;
    book.fields.push_back(authors);
    FieldDescription price;
    price.name = "price";
    price.value.nillable = true;
    price.value.simple.builtin = "double";
    price.value.simple.kind = anch::xsd::SimpleKind::FLOAT;
    price.value.simple.minimum(0.0, true);
    book.fields.push_back(price);
    FieldDescription publisher;
    publisher.name = "publisher";
    publisher.value.kind = ValueKind::OBJECT;
    publisher.value.nillable = true;
    publisher.value.object = "publisher";
    book.fields.push_back(publisher);
    FieldDescription labels;
    labels.name = "labels";
    labels.value.kind = ValueKind::MAP;
    labels.value.maxEntries = 5;
    labels.value.entries = std::make_shared<anch::xsd::ValueDescription>();
    labels.value.entries->simple.builtin = "int";
    labels.value.entries->simple.kind = anch::xsd::SimpleKind::DECIMAL;
    labels.value.entries->simple.minimum(1, false);
    book.fields.push_back(labels);
    FieldDescription name;
    name.name = "name";
    name.required = true;
    name.value.simple.note("custom constraint (known)");
    descriptions.objects["publisher"].fields.push_back(name);
    descriptions.roots.push_back("book");
    return descriptions;
  }

}

void
testDescriptions() {
  // Described types
  const anch::xsd::Descriptions described = anch::xsd::describe<Book>();
  anch::ut::assertThat(described.roots.size() == 1 && described.objects.size() == 2, "Book and Publisher expected");
  const anch::xsd::ObjectDescription& book = described.objects.at(described.roots.front());
  anch::ut::assertThat(book.element && book.element->name == "book" && book.element->ns == "urn:books"
		       && book.fields.size() == 6, "Book description");
  const anch::xsd::FieldDescription& isbn = book.fields[0];
  anch::ut::assertThat(isbn.name == "isbn" && isbn.kind == anch::xsd::FieldKind::ATTRIBUTE && isbn.required
		       && isbn.value.simple.facets.patterns == std::vector<std::string>{"[0-9]{13}"}, "isbn field");
  const anch::xsd::FieldDescription& authors = book.fields[2];
  anch::ut::assertThat(authors.name == "author" && authors.collection && authors.wrapper == "authors"
		       && authors.maxItems == 3 && !authors.required, "authors field");
  const anch::xsd::FieldDescription& publisher = book.fields[4];
  anch::ut::assertThat(publisher.value.kind == anch::xsd::ValueKind::OBJECT && publisher.value.nillable
		       && described.objects.contains(publisher.value.object)
		       && !described.objects.at(publisher.value.object).element, "publisher field");
  // Hand-written descriptions: same schemas and warnings as the described types
  const anch::xsd::Generated generated = anch::xsd::generate<Book>();
  const anch::xsd::Generated hand = anch::xsd::generate(bookDescriptions());
  anch::ut::assertThat(hand.schemas == generated.schemas, "Same schemas expected:\n{}\n{}",
		       anch::xsd::write(*hand.schemas.find("urn:books")),
		       anch::xsd::write(*generated.schemas.find("urn:books")));
  anch::ut::assertThat(hand.warnings == generated.warnings && hand.warnings == std::vector<std::string>{
      "/book/publisher/name: custom constraint (known) is not expressed by the schema"}, "Same warnings expected");
  // Errors
  anch::xsd::Descriptions descriptions = bookDescriptions();
  descriptions.objects["book"].fields[4].value.object = "unknown";
  anch::ut::assertTrue(logicError([&descriptions]() { anch::xsd::generate(descriptions); }, "unknown object 'unknown'"),
		       "Unknown object");
  descriptions = bookDescriptions();
  descriptions.roots.push_back("publisher");
  anch::ut::assertTrue(logicError([&descriptions]() { anch::xsd::generate(descriptions); },
				  "root object 'publisher' has no element"), "Root without element");
  descriptions = bookDescriptions();
  descriptions.objects["book"].fields[4].kind = anch::xsd::FieldKind::ATTRIBUTE;
  anch::ut::assertTrue(logicError([&descriptions]() { anch::xsd::generate(descriptions); },
				  "/book: XML attributes and texts are scalars"), "Object attribute");
  descriptions = bookDescriptions();
  descriptions.objects["book"].fields[5].value.entries.reset();
  anch::ut::assertTrue(logicError([&descriptions]() { anch::xsd::generate(descriptions); },
				  "/book/labels: map without entries value"), "Map without entries");
}

namespace {

  /*! Resolver of written schemas */
  anch::xsd::Resolver
  resolverOf(const std::map<std::string, std::string>& documents) {
    return [documents](std::string_view location, std::string_view) -> anch::xsd::Source {
      auto iter = documents.find(std::string(location));
      if(iter == documents.end()) {
	return anch::xsd::Source{std::string(location), nullptr};
      }
      return anch::xsd::Source{iter->first, std::make_unique<std::istringstream>(iter->second)};
    };
  }

  /*! Schema error raised by a schema document */
  std::optional<anch::xsd::SchemaError>
  schemaError(const std::string& body, const anch::xsd::Resolver& resolver = {}) {
    std::istringstream input("<xs:schema xmlns:xs=\"http://www.w3.org/2001/XMLSchema\" targetNamespace=\"urn:t\""
			     " xmlns:t=\"urn:t\">" + body + "</xs:schema>");
    try {
      anch::xsd::parse(input, "t.xsd", resolver);
    } catch(const anch::xsd::SchemaError& error) {
      return error;
    }
    return std::nullopt;
  }

  void
  refuse(const std::string& body, std::string_view path, std::string_view message,
	 const anch::xsd::Resolver& resolver = {}) {
    std::optional<anch::xsd::SchemaError> error = schemaError(body, resolver);
    anch::ut::assertThat(error && error->getPath() == path
			 && std::string_view(error->what()).find(message) != std::string_view::npos,
			 "'{}' should be refused: {}", body, error ? error->what() : "accepted");
  }

}

void
testRoundTrip() {
  // Generated schemas -> documents -> parsed schemas: same model
  const anch::xsd::Generated generated = anch::xsd::generate<Counter, Pet>();
  std::map<std::string, std::string> documents;
  for(const auto& [uri, schema] : generated.schemas.schemas()) {
    documents[schema.location] = anch::xsd::write(schema);
  }
  for(const auto& [uri, schema] : generated.schemas.schemas()) {
    std::istringstream input(documents[schema.location]);
    const anch::xsd::SchemaSet parsed = anch::xsd::parse(input, schema.location, resolverOf(documents));
    for(const auto& [parsedUri, parsedSchema] : parsed.schemas()) {
      anch::ut::assertThat(generated.schemas.find(parsedUri) != nullptr
			   && *generated.schemas.find(parsedUri) == parsedSchema,
			   "Schema '{}' read from '{}' differs:\n{}", parsedUri, schema.location,
			   anch::xsd::write(parsedSchema));
    }
  }
}

void
testParse() {
  const anch::xsd::SchemaSet set = anch::xsd::load("xsd-main.xsd");
  anch::ut::assertThat(set.schemas().size() == 2, "Two namespaces expected");
  const anch::xsd::Schema& shop = *set.find("urn:shop");
  anch::ut::assertThat(shop.location == "xsd-main.xsd" && shop.documentation == "Shop" && shop.imports.size() == 1
		       && shop.imports[0].uri == "urn:types" && shop.complexTypes.size() == 2, "Shop schema");
  // Default namespace, other prefix, included component
  const anch::xsd::Element* order = set.element(QName{"urn:shop", "order"});
  const anch::xsd::ComplexType* type = set.complexType(QName{"urn:shop", "order"});
  anch::ut::assertThat(order != nullptr && order->type.name == QName{"urn:shop", "order"} && type != nullptr
		       && type->base == QName{"urn:shop", "entity"} && !type->simpleContent
		       && set.complexType(QName{"urn:shop", "entity"}) != nullptr
		       && set.complexType(QName{"urn:shop", "entity"})->attributes[0].fixed == "1", "Order type");
  const anch::xsd::Element& line = child(*type, "line");
  anch::ut::assertThat(!line.maxOccurs && line.qualified && line.type.complex
		       && child(*line.type.complex, "code").ref == QName{"urn:types", "code"}
		       && child(*line.type.complex, "quantity").type.name == QName{"urn:types", "quantity"}
		       && child(*line.type.complex, "quantity").defaultValue == "1"
		       && child(*line.type.complex, "price").nillable, "Line element");
  anch::ut::assertThat(!child(*type, "comment").qualified && attribute(*type, "status").required
		       && attribute(*type, "priority").ref == QName{"urn:types", "priority"}, "Form and attributes");
  // List with facets
  const anch::xsd::SimpleType* tags = set.simpleType(QName{"urn:shop", "tags"});
  anch::ut::assertThat(tags != nullptr && tags->list && tags->base.name == xs("NCName") && tags->facets.maxLength == 3,
		       "Tags list");
  // Imported schema
  const anch::xsd::SimpleType* quantity = set.simpleType(QName{"urn:types", "quantity"});
  const anch::xsd::ComplexType* amount = set.complexType(QName{"urn:types", "amount"});
  anch::ut::assertThat(quantity != nullptr && quantity->facets.minExclusive == "0" && quantity->facets.totalDigits == 5
		       && amount != nullptr && amount->simpleContent && amount->base == QName{"urn:types", "quantity"}
		       && set.element(QName{"urn:types", "code"})->type.simple->facets.patterns
		       == std::vector<std::string>{"[A-Z]{3}-\\d+"}
		       && set.attribute(QName{"urn:types", "priority"})->defaultValue == "false", "Types schema");
}

void
testParseErrors() {
  refuse("<xs:complexType name=\"c\"><xs:choice/></xs:complexType>",
	 "t.xsd:/xs:schema/xs:complexType[@name='c']/xs:choice", "xs:choice is not supported");
  refuse("<xs:complexType name=\"c\"><xs:sequence><xs:element name=\"e\"><xs:complexType><xs:all/></xs:complexType>"
	 "</xs:element></xs:sequence></xs:complexType>",
	 "t.xsd:/xs:schema/xs:complexType[@name='c']/xs:sequence/xs:element[@name='e']/xs:complexType/xs:all",
	 "xs:all is not supported");
  refuse("<xs:element name=\"e\" type=\"p:t\"/>", "t.xsd:/xs:schema/xs:element[@name='e']", "prefix 'p' is not declared");
  refuse("<xs:element name=\"e\" abstract=\"true\"/>", "t.xsd:/xs:schema/xs:element[@name='e']", "abstract");
  refuse("<xs:element name=\"e\" foo=\"bar\"/>", "t.xsd:/xs:schema/xs:element[@name='e']", "'foo' is not supported");
  refuse("<xs:element name=\"e\"/><xs:element name=\"e\"/>", "t.xsd:/xs:schema/xs:element[@name='e']",
	 "declared twice");
  refuse("<xs:complexType name=\"c\"><xs:sequence maxOccurs=\"2\"/></xs:complexType>",
	 "t.xsd:/xs:schema/xs:complexType[@name='c']/xs:sequence", "sequences occur once");
  refuse("<xs:complexType name=\"c\"><xs:sequence><xs:element name=\"e\" minOccurs=\"2\" maxOccurs=\"1\"/>"
	 "</xs:sequence></xs:complexType>", "t.xsd:/xs:schema/xs:complexType[@name='c']/xs:sequence/xs:element[@name='e']",
	 "maxOccurs is lower");
  refuse("<xs:simpleType name=\"s\"><xs:union memberTypes=\"xs:int\"/></xs:simpleType>",
	 "t.xsd:/xs:schema/xs:simpleType[@name='s']/xs:union", "xs:union is not supported");
  refuse("<xs:simpleType name=\"s\"><xs:restriction base=\"xs:int\"><xs:minLength value=\"-1\"/></xs:restriction>"
	 "</xs:simpleType>", "t.xsd:/xs:schema/xs:simpleType[@name='s']/xs:restriction/xs:minLength",
	 "not a non negative integer");
  refuse("<xs:include schemaLocation=\"other.xsd\"/>", "t.xsd:/xs:schema/xs:include", "needs a resolver");
  refuse("<xs:group name=\"g\"/>", "t.xsd:/xs:schema/xs:group[@name='g']", "xs:group is not supported");
  refuse("<xs:element name=\"e\">text</xs:element>", "t.xsd:/xs:schema/xs:element[@name='e']", "unexpected text");
  // Imported documents
  const anch::xsd::Resolver resolver = resolverOf({
      {"other.xsd", "<xs:schema xmlns:xs=\"http://www.w3.org/2001/XMLSchema\" targetNamespace=\"urn:other\">"
       "<xs:element name=\"o\"><xs:any/></xs:element></xs:schema>"}});
  refuse("<xs:import namespace=\"urn:x\" schemaLocation=\"other.xsd\"/>", "other.xsd:/xs:schema",
	 "target namespace 'urn:other' is not the expected one ('urn:x')", resolver);
  refuse("<xs:import namespace=\"urn:other\" schemaLocation=\"other.xsd\"/>",
	 "other.xsd:/xs:schema/xs:element[@name='o']/xs:any", "xs:any is not supported", resolver);
  refuse("<xs:import namespace=\"urn:y\" schemaLocation=\"missing.xsd\"/>", "t.xsd:/xs:schema/xs:import",
	 "'missing.xsd' is not found", resolver);
  refuse("<xs:import namespace=\"urn:y\" schemaLocation=\"http://example.com/y.xsd\"/>", "t.xsd",
	 "is not a local file", anch::xsd::fileResolver());
  // Not a schema
  std::istringstream input("<schema/>");
  bool raised = false;
  try {
    anch::xsd::parse(input);
  } catch(const anch::xsd::SchemaError& error) {
    raised = error.getPath() == "/schema";
  }
  anch::ut::assertTrue(raised, "Root element has to be xs:schema");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH XML schemas unit tests")
    .description("Test AnCH XML schemas generation, reading and validation")
    .add("generate", testGenerate)
    .add("namespaces", testNamespaces)
    .add("errors", testErrors)
    .add("descriptions", testDescriptions)
    .add("round-trip", testRoundTrip)
    .add("parse", testParse)
    .add("parse-errors", testParseErrors)
    ;
}

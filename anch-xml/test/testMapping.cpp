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
#include "xml/format.hpp"
#include "xml/xml.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::xml::ErrorCode;
using anch::xml::MappingError;
using anch::xml::MappingOptions;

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
  bool operator==(const Price&) const = default;
};

template<>
struct anch::Mapping<Price> {
  static void
  registerObject(anch::ObjectMapper<Price> auto& mapper) {
    mapper
      .registerField("currency", &Price::currency, anch::xml::attribute, anch::val::required)
      .registerField("amount", &Price::amount, anch::xml::text, anch::val::minimum(0))
      ;
  }
};

struct Owner {
  std::string name;
  std::optional<std::string> email;
  bool operator==(const Owner&) const = default;
};

template<>
struct anch::Mapping<Owner> {
  static void
  registerObject(anch::ObjectMapper<Owner> auto& mapper) {
    mapper
      .registerField("name", &Owner::name, anch::val::required)
      .registerField("email", &Owner::email)
      ;
  }
};

struct Pet {
  int64_t id = 0;
  Status status = Status::AVAILABLE;
  std::string name;
  std::optional<int> age;
  std::vector<std::string> tags;
  std::list<std::string> photos;
  std::optional<Owner> owner;
  Price price;
  std::map<std::string, std::string> attributes;
  std::string note;
  bool vaccinated = false;
  double weight = 0;
  std::shared_ptr<Pet> parent;

  bool
  operator==(const Pet& other) const {
    return id == other.id && status == other.status && name == other.name && age == other.age && tags == other.tags
      && photos == other.photos && owner == other.owner && price == other.price && attributes == other.attributes
      && note == other.note && vaccinated == other.vaccinated
      && (weight == other.weight || (std::isnan(weight) && std::isnan(other.weight)))
      && ((!parent && !other.parent) || (parent && other.parent && *parent == *other.parent));
  }
};

template<>
struct anch::Mapping<Pet> {
  static void
  registerObject(anch::ObjectMapper<Pet> auto& mapper) {
    mapper
      .registerField("id", &Pet::id, anch::xml::attribute, anch::val::required)
      .registerField("status", &Pet::status, anch::xml::attribute)
      .registerField("name", &Pet::name, anch::val::required, anch::val::minLength(1), anch::val::maxLength(20))
      .registerField("age", &Pet::age, anch::val::minimum(0))
      .registerField("tag", &Pet::tags, anch::val::maxItems(3), anch::val::items(anch::val::maxLength(5)))
      .registerField("photo", &Pet::photos, anch::xml::wrapped("photos"))
      .registerField("owner", &Pet::owner)
      .registerField("price", &Pet::price)
      .registerField("attributes", &Pet::attributes)
      .registerField("note", &Pet::note, anch::xml::ns("urn:notes"), anch::xml::collapse)
      .registerField("vaccinated", &Pet::vaccinated)
      .registerField("weight", &Pet::weight)
      .registerField("parent", &Pet::parent)
      ;
  }
};

template<>
struct anch::xml::Element<Pet> {
  static constexpr std::string_view name = "pet";
  static constexpr std::string_view ns = "urn:pets";
};

// Getter and setter only fields, element without namespace
struct Counter {
  int value = 0;
  int read = 0;
  int doubled() const { return value * 2; }
};

template<>
struct anch::Mapping<Counter> {
  static void
  registerObject(anch::ObjectMapper<Counter> auto& mapper) {
    mapper
      .registerField("value", &Counter::value)
      .registerField("doubled", std::function<int(const Counter&)>(&Counter::doubled))
      .registerField("input", std::function<void(Counter&, const int&)>([](Counter& counter, const int& value) {
	counter.read = value;
      }))
      ;
  }
};

template<>
struct anch::xml::Element<Counter> {
  static constexpr std::string_view name = "counter";
};
// XML names different from the names of the fields (kept by the other formats)
struct Book {
  int id = 0;
  std::string title;
  std::vector<std::string> photoUrls;
  std::vector<std::string> tags;
  bool operator==(const Book&) const = default;
};

template<>
struct anch::Mapping<Book> {
  static void
  registerObject(anch::ObjectMapper<Book> auto& mapper) {
    mapper
      .registerField("identifier", &Book::id, anch::xml::attribute, anch::xml::name("id"), anch::val::required)
      .registerField("title", &Book::title, anch::xml::name("label"), anch::val::required)
      .registerField("photoUrls", &Book::photoUrls, anch::xml::wrapped("photoUrls"), anch::xml::name("photoUrl"),
		     anch::val::items(anch::val::maxLength(8)))
      .registerField("tags", &Book::tags, anch::xml::name("tag"))
      ;
  }
};

template<>
struct anch::xml::Element<Book> {
  static constexpr std::string_view name = "book";
};
// Model -

static_assert(anch::ObjectMapper<anch::xml::ObjectMapper<Pet>, Pet>);
static_assert(anch::xml::Mappable<Pet> && anch::xml::Mappable<std::vector<Pet>>
	      && anch::xml::Mappable<std::map<std::string, Pet>> && !anch::xml::Mappable<Owner>
	      && !anch::xml::Mappable<int>);

namespace {

  Pet
  rex() {
    Pet pet;
    pet.id = 1;
    pet.status = Status::SOLD;
    pet.name = "Rex & co";
    pet.age = 3;
    pet.tags = {"dog", "big"};
    pet.photos = {"a.png", "b.png"};
    pet.owner = Owner{"Jane", std::nullopt};
    pet.price = Price{"EUR", 12.5};
    pet.attributes = {{"color", "brown"}};
    pet.note = "good dog";
    pet.vaccinated = true;
    pet.weight = -std::numeric_limits<double>::infinity();
    pet.parent = std::make_shared<Pet>();
    pet.parent->id = 2;
    pet.parent->name = "Max";
    pet.parent->price = Price{"USD", 0};
    return pet;
  }

  const std::string REX = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
    "<pet xmlns=\"urn:pets\" id=\"1\" status=\"sold\"><name>Rex &amp; co</name><age>3</age><tag>dog</tag><tag>big</tag>"
    "<photos><photo>a.png</photo><photo>b.png</photo></photos><owner><name>Jane</name></owner>"
    "<price currency=\"EUR\">12.5</price><attributes><entry><key>color</key><value>brown</value></entry></attributes>"
    "<note xmlns=\"urn:notes\">good dog</note><vaccinated>true</vaccinated><weight>-INF</weight>"
    "<parent id=\"2\" status=\"available\"><name>Max</name><photos/><price currency=\"USD\">0</price><attributes/>"
    "<note xmlns=\"urn:notes\"></note><vaccinated>false</vaccinated><weight>0</weight></parent></pet>";

  Pet
  read(const std::string& xml, const MappingOptions& options = MappingOptions()) {
    std::istringstream input(xml);
    return anch::xml::deserialize<Pet>(input, options);
  }

  std::optional<MappingError>
  error(const std::string& xml, const MappingOptions& options = MappingOptions()) {
    try {
      read(xml, options);
    } catch(const MappingError& err) {
      return err;
    }
    return std::nullopt;
  }

  void
  refuse(const std::string& body, ErrorCode code, const std::string& path,
	 const MappingOptions& options = MappingOptions()) {
    const std::string xml = "<pet xmlns=\"urn:pets\" id=\"1\">" + body + "</pet>";
    std::optional<MappingError> err = error(xml, options);
    anch::ut::assertThat(err.has_value(), "'{}' should be refused", body);
    anch::ut::assertThat(err->getErrorCode() == code && err->getPath() == path, "'{}': code {}, path '{}' ({})", body,
			 static_cast<int>(err->getErrorCode()), err->getPath(), err->what());
  }

}

void
testWrite() {
  const std::string written = anch::xml::serialize(rex());
  anch::ut::assertThat(written == REX, "Unexpected XML:\n{}\n{}", written, REX);
}

void
testRead() {
  const Pet pet = read(REX);
  anch::ut::assertThat(pet == rex(), "Unexpected pet {}", pet.name);
  // Indentation, xsi:nil, white spaces of scalars, attributes order, comments
  const std::string xml = "<?xml version=\"1.0\"?>\n<!-- pet -->\n"
    "<p:pet xmlns:p=\"urn:pets\" xmlns:n=\"urn:notes\" xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\""
    " status=\" sold \" id=\" 7\">\n"
    "  <p:name>  Rex  </p:name>\n  <p:age xsi:nil=\"true\"/>\n  <!-- tags -->\n  <p:tag>a</p:tag>\n"
    "  <p:price currency=\"EUR\"> 1e2 </p:price>\n  <n:note>\n  a \t b\n </n:note>\n"
    "  <p:vaccinated> 1 </p:vaccinated>\n  <p:weight>NaN</p:weight>\n</p:pet>\n";
  const Pet other = read(xml);
  anch::ut::assertThat(other.id == 7 && other.status == Status::SOLD && other.name == "  Rex  " && !other.age
		       && other.tags == std::vector<std::string>{"a"} && other.price.amount == 100.0
		       && other.note == "a b" && other.vaccinated && std::isnan(other.weight) && !other.owner,
		       "Unexpected pet '{}' '{}'", other.name, other.note);
}

void
testRoundTrip() {
  MappingOptions options;
  options.prettify_nbs = 2;
  const Pet pet = rex();
  const std::string written = anch::xml::serialize(pet, options);
  anch::ut::assertThat(read(written) == pet, "Round trip:\n{}", written);
  // Getters and setters, element without namespace
  Counter counter;
  counter.value = 21;
  const std::string text = anch::xml::serialize(counter);
  anch::ut::assertThat(text == "<?xml version=\"1.0\" encoding=\"UTF-8\"?><counter><value>21</value>"
		       "<doubled>42</doubled></counter>", "Counter: {}", text);
  std::istringstream input("<counter><value>1</value><input>5</input></counter>");
  const Counter readCounter = anch::xml::deserialize<Counter>(input);
  anch::ut::assertThat(readCounter.value == 1 && readCounter.read == 5, "Counter read");
}

void
testErrors() {
  // Order, repetition, unknown fields
  refuse("<name>a</name><tag>a</tag><age>1</age>", ErrorCode::UNEXPECTED_FIELD, "/pet");
  refuse("<age>1</age><name>a</name>", ErrorCode::MISSING_FIELD, "/pet/name"); // name skipped
  refuse("<name>a</name><name>b</name>", ErrorCode::UNEXPECTED_FIELD, "/pet");
  refuse("<name>a</name><other/>", ErrorCode::UNEXPECTED_FIELD, "/pet");
  refuse("<name>a</name><note>x</note>", ErrorCode::UNEXPECTED_FIELD, "/pet"); // namespace of note
  MappingOptions ignore;
  ignore.deserialize_ignore_unknown_field = true;
  std::optional<MappingError> err = error("<pet xmlns=\"urn:pets\" id=\"1\" x=\"y\"><name>a</name><other><name/></other>"
					  "<price currency=\"EUR\">1</price></pet>", ignore);
  anch::ut::assertThat(!err, "Unknown fields ignored: {}", err ? err->what() : "");
  err = error("<pet xmlns=\"urn:pets\" id=\"1\" x=\"y\"><name>a</name></pet>");
  anch::ut::assertThat(err && err->getErrorCode() == ErrorCode::UNEXPECTED_FIELD, "Unknown attribute");
  // Missing required fields
  err = error("<pet xmlns=\"urn:pets\"><name>a</name></pet>");
  anch::ut::assertThat(err && err->getErrorCode() == ErrorCode::MISSING_FIELD && err->getPath() == "/pet/@id",
		       "Missing attribute: {}", err ? err->what() : "none");
  refuse("<age>1</age>", ErrorCode::MISSING_FIELD, "/pet/name");
  refuse("<name>a</name><price>1</price>", ErrorCode::MISSING_FIELD, "/pet/price/@currency");
  MappingOptions unchecked;
  unchecked.deserialize_check_constraints = false;
  err = error("<pet xmlns=\"urn:pets\"><age>-1</age></pet>", unchecked);
  anch::ut::assertThat(!err, "Constraints not checked: {}", err ? err->what() : "");
  // Values and constraints, with their path
  refuse("<name>a</name><age>x</age>", ErrorCode::INVALID_FORMAT, "/pet/age");
  refuse("<name>a</name><age>-1</age>", ErrorCode::CONSTRAINT_VIOLATION, "/pet/age");
  refuse("<name></name>", ErrorCode::CONSTRAINT_VIOLATION, "/pet/name");
  refuse("<name>a</name><tag>a</tag><tag>toolong</tag>", ErrorCode::CONSTRAINT_VIOLATION, "/pet/tag[2]");
  refuse("<name>a</name><tag>a</tag><tag>b</tag><tag>c</tag><tag>d</tag>", ErrorCode::CONSTRAINT_VIOLATION, "/pet/tag");
  refuse("<name>a</name><photos><photo>a</photo><photo><x/></photo></photos>", ErrorCode::UNEXPECTED_FIELD,
	 "/pet/photos/photo[2]");
  refuse("<name>a</name><owner><email>x</email></owner>", ErrorCode::MISSING_FIELD, "/pet/owner/name");
  refuse("<name>a</name><price currency=\"EUR\">-1</price>", ErrorCode::CONSTRAINT_VIOLATION, "/pet/price/text()");
  refuse("<name>a</name><attributes><entry><key>k</key><value><x/></value></entry></attributes>",
	 ErrorCode::UNEXPECTED_FIELD, "/pet/attributes/entry[key='k']/value");
  refuse("<name>a</name><parent id=\"2\"><name>b</name><age>z</age></parent>", ErrorCode::INVALID_FORMAT,
	 "/pet/parent/age");
  refuse("<name>a <b/></name>", ErrorCode::UNEXPECTED_FIELD, "/pet/name");
  refuse("<name>a</name>text", ErrorCode::INVALID_FORMAT, "/pet");
  // xsi attributes, as XML Schema
  const std::string xsi = " xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\"";
  refuse("<name" + xsi + " xsi:nil=\"true\"/>", ErrorCode::UNEXPECTED_FIELD, "/pet/name");
  refuse("<name" + xsi + " xsi:nil=\"no\">a</name>", ErrorCode::INVALID_FORMAT, "/pet/name");
  refuse("<name" + xsi + " xsi:type=\"xs:string\">a</name>", ErrorCode::UNEXPECTED_FIELD, "/pet/name");
  refuse("<name>a</name><age" + xsi + " xsi:nil=\"true\"> </age>", ErrorCode::INVALID_FORMAT, "/pet/age");
  err = error("<pet xmlns=\"urn:pets\" id=\"1\"" + xsi + " xsi:nil=\"false\"><name" + xsi
	      + " xsi:nil=\"0\">a</name><age xsi:nil=\"true\"/></pet>");
  anch::ut::assertThat(!err, "xsi:nil false and nil value: {}", err ? err->what() : "");
  err = error("<pet xmlns=\"urn:pets\" id=\"x\"><name>a</name></pet>");
  anch::ut::assertThat(err && err->getErrorCode() == ErrorCode::INVALID_FORMAT && err->getPath() == "/pet/@id"
		       && err->getLine() == 1, "Invalid attribute: {}", err ? err->what() : "none");
  // Root element
  err = error("<pet id=\"1\"><name>a</name></pet>");
  anch::ut::assertThat(err && err->getErrorCode() == ErrorCode::UNEXPECTED_FIELD, "Root namespace");
  err = error("<dog xmlns=\"urn:pets\" id=\"1\"/>");
  anch::ut::assertThat(err && err->getErrorCode() == ErrorCode::UNEXPECTED_FIELD, "Root name");
  // Writing
  MappingOptions check;
  check.serialize_check_constraints = true;
  Pet pet = rex();
  pet.tags.push_back("toolong");
  try {
    anch::xml::serialize(pet, check);
    anch::ut::assertTrue(false, "Constraint violation expected");
  } catch(const MappingError& violation) {
    anch::ut::assertThat(violation.getErrorCode() == ErrorCode::CONSTRAINT_VIOLATION
			 && violation.getPath() == "/pet/tag[3]", "Write violation: {}", violation.what());
  }
  anch::ut::assertTrue(!anch::xml::serialize(pet).empty(), "Constraints not checked by default");
}

void
testCollections() {
  const std::vector<Pet> pets{rex(), rex()};
  MappingOptions options;
  options.collection_name = "pets";
  const std::string written = anch::xml::serialize(pets, options);
  anch::ut::assertThat(written.starts_with("<?xml version=\"1.0\" encoding=\"UTF-8\"?><pets xmlns=\"urn:pets\"><pet id"),
		       "Collection: {}", written);
  std::istringstream input(written);
  std::vector<Pet> readPets;
  anch::xml::deserialize(readPets, input, options);
  anch::ut::assertThat(readPets == pets, "Collection read: {} pets", readPets.size());
  // Set, list
  std::list<Pet> list;
  std::istringstream listInput(written);
  anch::xml::deserialize(list, listInput, options);
  anch::ut::assertThat(list.size() == 2, "List read");
  // Map
  const std::map<std::string, Pet> map{{"rex", rex()}};
  const std::string mapText = anch::xml::serialize(map);
  std::istringstream mapInput(mapText);
  std::map<std::string, Pet> readMap;
  anch::xml::deserialize(readMap, mapInput);
  anch::ut::assertThat(readMap == map, "Map: {}", mapText);
  // Flux
  anch::Flux<Pet> flux;
  std::vector<Pet> pushed;
  flux.setConsumer([&pushed](const Pet& pet) { pushed.push_back(pet); });
  flux.ready();
  std::istringstream fluxInput(written);
  anch::xml::deserialize(flux, fluxInput, options);
  anch::ut::assertThat(pushed == pets, "Flux read: {} pets", pushed.size());
  // Errors in items
  std::istringstream invalid("<items xmlns=\"urn:pets\"><pet id=\"1\"><name>a</name></pet><pet><name>a</name></pet>"
			     "</items>");
  try {
    std::vector<Pet> values;
    anch::xml::deserialize(values, invalid);
    anch::ut::assertTrue(false, "Missing attribute expected");
  } catch(const MappingError& err) {
    anch::ut::assertThat(err.getPath() == "/items/pet[2]/@id", "Item path: {}", err.what());
  }
}

void
testFormat() {
  anch::xml::XMLMapper mapper;
  const std::string text = mapper.serialize(rex());
  std::istringstream input(text);
  anch::ut::assertThat(mapper.deserialize<Pet>(input) == rex() && text == REX, "XMLMapper");
  std::ostringstream out;
  anch::xml::XmlFormat::serialize(std::vector<Pet>{rex()}, out, anch::xml::XmlFormat::defaultOptions());
  std::istringstream formatInput(out.str());
  std::vector<Pet> pets;
  anch::xml::XmlFormat::deserialize(pets, formatInput, anch::xml::XmlFormat::defaultOptions());
  anch::ut::assertThat(pets.size() == 1 && pets[0] == rex() && anch::xml::XmlFormat::MEDIA_TYPE == "application/xml",
		       "XmlFormat");
}

void
testNames() {
  const Book book{7, "Dune", {"a.png", "b.png"}, {"sf"}};
  const std::string xml = "<?xml version=\"1.0\" encoding=\"UTF-8\"?><book id=\"7\"><label>Dune</label>"
    "<photoUrls><photoUrl>a.png</photoUrl><photoUrl>b.png</photoUrl></photoUrls><tag>sf</tag></book>";
  const std::string written = anch::xml::serialize(book);
  anch::ut::assertThat(written == xml, "Written: {}", written);
  std::istringstream input(xml);
  anch::ut::assertThat(anch::xml::deserialize<Book>(input) == book, "Book is not read");
  // Paths and unknown fields with the XML names
  const auto refused = [](const std::string& doc, ErrorCode code, const std::string& path) {
    try {
      std::istringstream in(doc);
      anch::xml::deserialize<Book>(in);
    } catch(const MappingError& err) {
      anch::ut::assertThat(err.getErrorCode() == code && err.getPath() == path, "'{}': code {}, path '{}' ({})", doc,
			   static_cast<int>(err.getErrorCode()), err.getPath(), err.what());
      return;
    }
    anch::ut::assertThat(false, "'{}' should be refused", doc);
  };
  refused("<book id=\"7\"></book>", ErrorCode::MISSING_FIELD, "/book/label");
  refused("<book><label>Dune</label></book>", ErrorCode::MISSING_FIELD, "/book/@id");
  refused("<book id=\"7\"><title>Dune</title></book>", ErrorCode::UNEXPECTED_FIELD, "/book");
  refused("<book id=\"7\"><label>Dune</label><photoUrls><photoUrl>a.png</photoUrl><photoUrl><x/></photoUrl>"
	  "</photoUrls></book>", ErrorCode::UNEXPECTED_FIELD, "/book/photoUrls/photoUrl[2]");
  refused("<book id=\"7\"><label>Dune</label><photoUrls><photo>a.png</photo></photoUrls></book>",
	  ErrorCode::UNEXPECTED_FIELD, "/book/photoUrls");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH XML objects mapping unit tests")
    .description("Test AnCH XML objects mapping: fields, options, collections, errors and paths")
    .add("write", testWrite)
    .add("read", testRead)
    .add("round-trip", testRoundTrip)
    .add("errors", testErrors)
    .add("collections", testCollections)
    .add("format", testFormat)
    .add("names", testNames)
    ;
}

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
#include "xml/xml.hpp"
#include "xsd/generator.hpp"
#include "xsd/validator.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <sstream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::xml::ErrorCode;
using anch::xml::MappingError;
using anch::xsd::Validator;

// Model +
enum class Kind { CAT, DOG };

template<>
struct anch::ScalarMapping<Kind> {
  static constexpr std::array values{
    anch::ScalarValue<Kind>{Kind::CAT, "cat"},
    anch::ScalarValue<Kind>{Kind::DOG, "dog"}
  };
};

struct Fee {
  std::string currency;
  double amount = 0;
};

template<>
struct anch::Mapping<Fee> {
  static void
  registerObject(anch::ObjectMapper<Fee> auto& mapper) {
    mapper
      .registerField("currency", &Fee::currency, anch::xml::attribute, anch::val::required, anch::val::length(3))
      .registerField("amount", &Fee::amount, anch::xml::text, anch::val::minimum(0))
      ;
  }
};

struct Animal {
  int64_t id = 0;
  Kind kind = Kind::CAT;
  std::string name;
  std::optional<int> age;
  std::vector<std::string> tags;
  std::vector<std::string> photos;
  std::optional<Fee> fee;
  std::map<std::string, std::string> attributes;
  std::string note;
  std::shared_ptr<Animal> parent;
  bool vaccinated = false;
  double weight = 0;
};

template<>
struct anch::Mapping<Animal> {
  static void
  registerObject(anch::ObjectMapper<Animal> auto& mapper) {
    mapper
      .registerField("id", &Animal::id, anch::xml::attribute, anch::val::required)
      .registerField("kind", &Animal::kind, anch::xml::attribute)
      .registerField("name", &Animal::name, anch::val::required, anch::val::minLength(1), anch::val::maxLength(20))
      .registerField("age", &Animal::age, anch::val::minimum(0), anch::val::exclusiveMaximum(50))
      .registerField("tag", &Animal::tags, anch::val::maxItems(3), anch::val::items(anch::val::maxLength(5)))
      .registerField("photo", &Animal::photos, anch::xml::wrapped("photos"),
		     anch::val::items(anch::val::xsdPattern("[a-z]+\\.png")))
      .registerField("fee", &Animal::fee)
      .registerField("attributes", &Animal::attributes)
      .registerField("note", &Animal::note, anch::xml::ns("urn:notes"), anch::xml::collapse)
      .registerField("parent", &Animal::parent)
      .registerField("vaccinated", &Animal::vaccinated)
      .registerField("weight", &Animal::weight)
      ;
  }
};

template<>
struct anch::xml::Element<Animal> {
  static constexpr std::string_view name = "animal";
  static constexpr std::string_view ns = "urn:animals";
};
// XML names different from the names of the fields
struct Book {
  int id = 0;
  std::string title;
  std::vector<std::string> photoUrls;
  std::vector<std::string> tags;
};

template<>
struct anch::Mapping<Book> {
  static void
  registerObject(anch::ObjectMapper<Book> auto& mapper) {
    mapper
      .registerField("identifier", &Book::id, anch::xml::attribute, anch::xml::name("id"), anch::val::required)
      .registerField("title", &Book::title, anch::xml::name("label"), anch::val::required)
      .registerField("photoUrls", &Book::photoUrls, anch::xml::wrapped("photoUrls"), anch::xml::name("photoUrl"))
      .registerField("tags", &Book::tags, anch::xml::name("tag"))
      ;
  }
};

template<>
struct anch::xml::Element<Book> {
  static constexpr std::string_view name = "book";
};
// Model -

namespace {

  /*! Check that a document is refused with an error code and a path */
  bool
  refused(const Validator& validator, std::string_view document, ErrorCode code, std::string_view path) {
    try {
      validator.validate(document);
    } catch(const MappingError& error) {
      if(error.getErrorCode() != code || error.getPath() != path) {
	anch::ut::assertThat(false, "Unexpected error for {}: {} (path '{}')", document, error.what(), error.getPath());
      }
      return true;
    }
    return false;
  }

  /*! Validator of a schema without target namespace with one root element 'v' of a type */
  Validator
  validatorOf(std::string_view declarations, std::string_view root) {
    std::istringstream input("<xs:schema xmlns:xs=\"http://www.w3.org/2001/XMLSchema\">" + std::string(declarations)
			     + "<xs:element name=\"v\" " + std::string(root) + "/></xs:schema>");
    return Validator(anch::xsd::parse(input));
  }

  std::string
  v(std::string_view value) {
    return "<v>" + std::string(value) + "</v>";
  }

  const Validator&
  animals() {
    static const Validator validator(anch::xsd::generate<Animal>().schemas);
    return validator;
  }

  const Validator&
  shop() {
    static const Validator validator(anch::xsd::load("xsd-main.xsd"));
    return validator;
  }

  const std::string_view ORDER = R"(<order xmlns="urn:shop" xmlns:t="urn:types" version="1" status="paid">
  <id>12</id>
  <line><t:code>ABC-1</t:code><quantity>2.5</quantity><price currency="EUR">10.25</price></line>
  <line><t:code>XYZ-22</t:code><price xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance" xsi:nil="true" currency="EUR"/></line>
  <tags>a b</tags>
  <comment xmlns="">ok</comment>
</order>)";

  std::string
  order(std::string_view from, std::string_view to) {
    std::string res(ORDER);
    const std::size_t index = res.find(from);
    anch::ut::assertThat(index != std::string::npos, "'{}' not found", from);
    return res.replace(index, from.size(), to);
  }

}

void
testGenerated() {
  Animal animal;
  animal.id = 42;
  animal.kind = Kind::DOG;
  animal.name = "Rex";
  animal.age = 3;
  animal.tags = {"good", "big"};
  animal.photos = {"rex.png"};
  animal.fee = Fee{"EUR", 12.5};
  animal.attributes = {{"color", "brown"}};
  animal.note = "  a   good   dog ";
  animal.parent = std::make_shared<Animal>();
  animal.parent->id = 1;
  animal.parent->name = "Max";
  animal.vaccinated = true;
  animal.weight = 1e300 * 1e10; // infinite: INF
  const std::string document = anch::xml::serialize(animal);
  animals().validate(document);
  Animal minimal;
  minimal.name = "A";
  animals().validate(anch::xml::serialize(minimal));
}

void
testGeneratedErrors() {
  const std::string_view head = R"(<animal xmlns="urn:animals" id="1">)";
  const auto doc = [head](std::string_view body) { return std::string(head) + std::string(body) + "</animal>"; };
  anch::ut::assertThat(refused(animals(), doc("<name>A</name><vaccinated>false</vaccinated><weight>0</weight>")
			       .replace(0, 7, "<beast"), ErrorCode::UNEXPECTED_FIELD, ""), "Undeclared root");
  anch::ut::assertThat(refused(animals(), doc("<vaccinated>false</vaccinated><weight>0</weight>"),
			       ErrorCode::MISSING_FIELD, "/animal/name"), "Missing name");
  anch::ut::assertThat(refused(animals(), doc("<name>A</name><weight>0</weight><vaccinated>false</vaccinated>"),
			       ErrorCode::UNEXPECTED_FIELD, "/animal"), "Order");
  anch::ut::assertThat(refused(animals(), doc("<name></name><vaccinated>false</vaccinated><weight>0</weight>"),
			       ErrorCode::CONSTRAINT_VIOLATION, "/animal/name"), "minLength");
  anch::ut::assertThat(refused(animals(), doc("<name>A</name><age>50</age><vaccinated>false</vaccinated>"
					      "<weight>0</weight>"), ErrorCode::CONSTRAINT_VIOLATION, "/animal/age"),
		       "exclusiveMaximum");
  anch::ut::assertThat(refused(animals(), doc("<name>A</name><tag>a</tag><tag>b</tag><tag>c</tag><tag>d</tag>"
					      "<vaccinated>false</vaccinated><weight>0</weight>"),
			       ErrorCode::UNEXPECTED_FIELD, "/animal"), "maxItems");
  anch::ut::assertThat(refused(animals(), doc("<name>A</name><tag>a</tag><tag>toolong</tag>"
					      "<vaccinated>false</vaccinated><weight>0</weight>"),
			       ErrorCode::CONSTRAINT_VIOLATION, "/animal/tag[2]"), "Items maxLength");
  anch::ut::assertThat(refused(animals(), doc("<name>A</name><photos><photo>a.jpg</photo></photos>"
					      "<vaccinated>false</vaccinated><weight>0</weight>"),
			       ErrorCode::CONSTRAINT_VIOLATION, "/animal/photos/photo[1]"), "Pattern");
  anch::ut::assertThat(refused(animals(), doc("<name>A</name><fee>1</fee><vaccinated>false</vaccinated>"
					      "<weight>0</weight>"), ErrorCode::MISSING_FIELD, "/animal/fee/@currency"),
		       "Required attribute");
  anch::ut::assertThat(refused(animals(), doc("<name>A</name><fee currency=\"EUR\">-1</fee>"
					      "<vaccinated>false</vaccinated><weight>0</weight>"),
			       ErrorCode::CONSTRAINT_VIOLATION, "/animal/fee/text()"), "Minimum of a text");
  anch::ut::assertThat(refused(animals(), doc("<name>A</name><vaccinated>yes</vaccinated><weight>0</weight>"),
			       ErrorCode::INVALID_FORMAT, "/animal/vaccinated"), "Boolean");
  anch::ut::assertThat(refused(animals(), doc("<name>A</name><vaccinated>0</vaccinated><weight>Infinity</weight>"),
			       ErrorCode::INVALID_FORMAT, "/animal/weight"), "Double");
  anch::ut::assertThat(refused(animals(), std::string(R"(<animal xmlns="urn:animals" id="1" kind="bird">)")
			       + "<name>A</name><vaccinated>0</vaccinated><weight>0</weight></animal>",
			       ErrorCode::CONSTRAINT_VIOLATION, "/animal/@kind"), "Enumeration");
  anch::ut::assertThat(refused(animals(), std::string(R"(<animal xmlns="urn:animals" id="1" color="red">)")
			       + "<name>A</name><vaccinated>0</vaccinated><weight>0</weight></animal>",
			       ErrorCode::UNEXPECTED_FIELD, "/animal/@color"), "Undeclared attribute");
  anch::ut::assertThat(refused(animals(), doc("<name xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\""
					      " xsi:nil=\"true\"/><vaccinated>0</vaccinated><weight>0</weight>"),
			       ErrorCode::UNEXPECTED_FIELD, "/animal/name/@nil"), "Not nillable");
  anch::ut::assertThat(refused(animals(), doc("<name>A</name>text<vaccinated>0</vaccinated><weight>0</weight>"),
			       ErrorCode::INVALID_FORMAT, "/animal"), "Text in an element only content");
  anch::ut::assertThat(refused(animals(), doc("<name>A</name><vaccinated>0<b/></vaccinated><weight>0</weight>"),
			       ErrorCode::UNEXPECTED_FIELD, "/animal/vaccinated"), "Element in a simple content");
  anch::ut::assertThat(refused(animals(), doc("<name>A</name><note>x</note><vaccinated>0</vaccinated>"
					      "<weight>0</weight>"), ErrorCode::UNEXPECTED_FIELD, "/animal"),
		       "Namespace of an element");
}

void
testHandWritten() {
  shop().validate(ORDER);
  shop().validate(order("<tags>a b</tags>", "<tags/>"));
  shop().validate(order(R"( version="1")", ""));
  shop().validate(order("<quantity>2.5</quantity>", "<quantity/>")); // default value
  anch::ut::assertThat(refused(shop(), order("<id>12</id>", "<id>0</id>"), ErrorCode::INVALID_FORMAT, "/order/id"),
		       "positiveInteger");
  anch::ut::assertThat(refused(shop(), order(R"(version="1")", R"(version="2")"), ErrorCode::CONSTRAINT_VIOLATION,
			       "/order/@version"), "Fixed attribute");
  anch::ut::assertThat(refused(shop(), order(R"( status="paid")", ""), ErrorCode::MISSING_FIELD, "/order/@status"),
		       "Required attribute");
  anch::ut::assertThat(refused(shop(), order("status=\"paid\"", "status=\" paid  \" t:priority=\"maybe\""),
			       ErrorCode::INVALID_FORMAT, "/order/@priority"), "Attribute reference");
  anch::ut::assertThat(refused(shop(), order("ABC-1", "AB-1"), ErrorCode::CONSTRAINT_VIOLATION,
			       "/order/line[1]/code"), "Pattern of a referenced element");
  anch::ut::assertThat(refused(shop(), order("<quantity>2.5</quantity>", "<quantity>2.555</quantity>"),
			       ErrorCode::CONSTRAINT_VIOLATION, "/order/line[1]/quantity"), "fractionDigits");
  anch::ut::assertThat(refused(shop(), order("<quantity>2.5</quantity>", "<quantity>12345.5</quantity>"),
			       ErrorCode::CONSTRAINT_VIOLATION, "/order/line[1]/quantity"), "totalDigits");
  anch::ut::assertThat(refused(shop(), order("10.25", "0"), ErrorCode::CONSTRAINT_VIOLATION,
			       "/order/line[1]/price/text()"), "minExclusive of a simple content base");
  anch::ut::assertThat(refused(shop(), order(R"( currency="EUR")", ""), ErrorCode::MISSING_FIELD,
			       "/order/line[1]/price/@currency"), "Attribute of a simple content");
  anch::ut::assertThat(refused(shop(), order("currency=\"EUR\"/>", "currency=\"EUR\">1</price>"),
			       ErrorCode::INVALID_FORMAT, "/order/line[2]/price"), "Content of a nil element");
  anch::ut::assertThat(refused(shop(), order("a b", "a b c d"), ErrorCode::CONSTRAINT_VIOLATION, "/order/tags"),
		       "List maxLength");
  anch::ut::assertThat(refused(shop(), order("a b", "a 1b"), ErrorCode::INVALID_FORMAT, "/order/tags"),
		       "List item");
  anch::ut::assertThat(refused(shop(), order(R"(<comment xmlns="">)", "<comment>"), ErrorCode::UNEXPECTED_FIELD,
			       "/order"), "Unqualified element");
  anch::ut::assertThat(refused(shop(), order("<id>12</id>", ""), ErrorCode::MISSING_FIELD, "/order/id"),
		       "Element of the base type");
  anch::ut::assertThat(refused(shop(), order("<tags>a b</tags>", "<tags>a</tags><tags>b</tags>"),
			       ErrorCode::UNEXPECTED_FIELD, "/order"), "maxOccurs");
  std::string noLine = order(R"(<line><t:code>XYZ-22</t:code><price xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance" xsi:nil="true" currency="EUR"/></line>)", "");
  noLine.replace(noLine.find("<line>"), noLine.find("</line>") + 7 - noLine.find("<line>"), "");
  anch::ut::assertThat(refused(shop(), noLine, ErrorCode::MISSING_FIELD, "/order/line"), "minOccurs");
}

void
testBuiltins() {
  const auto check = [](std::string_view type, std::initializer_list<std::string_view> valid,
			std::initializer_list<std::string_view> invalid) {
    const Validator validator = validatorOf("", "type=\"xs:" + std::string(type) + "\"");
    for(std::string_view value : valid) {
      try {
	validator.validate(v(value));
      } catch(const MappingError& error) {
	anch::ut::assertThat(false, "'{}' is a valid {}: {}", value, type, error.what());
      }
    }
    for(std::string_view value : invalid) {
      anch::ut::assertThat(refused(validator, v(value), ErrorCode::INVALID_FORMAT, "/v"), "'{}' is not a valid {}",
			   value, type);
    }
  };
  check("boolean", {"true", " false ", "1", "0"}, {"TRUE", "yes", ""});
  check("decimal", {"1", "-1.50", "+.5", "5.", " 007 "}, {".", "1e3", "1,5", "--1", ""});
  check("integer", {"0", "-123456789012345678901234567890"}, {"1.0", "+", "a"});
  check("byte", {"127", "-128", "+0"}, {"128", "-129"});
  check("unsignedLong", {"18446744073709551615"}, {"18446744073709551616", "-1"});
  check("positiveInteger", {"1", "0001"}, {"0", "-1"});
  check("double", {"1", "-1.5e-10", "INF", "+INF", "-INF", "NaN", ".5E3", "1e400"}, {"inf", "nan", "1e", "e3", "1.5f"});
  check("dateTime", {"2026-12-08T10:00:00Z", "2024-02-29T23:59:59.123+14:00", "-0001-01-01T00:00:00",
		     "2026-12-08T24:00:00"},
	{"2026-12-08t10:00:00z", "2025-02-29T00:00:00", "2026-12-08T10:00", "2026-12-08T10:00:00+15:00",
	 "02026-01-01T00:00:00", "2026-12-08T24:00:01"});
  check("date", {"2026-12-08", "2000-02-29", "12026-01-01Z"}, {"1900-02-29", "2026-13-01", "2026-1-1"});
  check("time", {"10:00:00", "23:59:59.5-05:00"}, {"25:00:00", "10:60:00"});
  check("duration", {"P1Y2M3DT4H5M6.5S", "-PT1M", "P1D"}, {"P", "PT", "P1S", "P1.5D", "P1M1Y"});
  check("gYearMonth", {"2026-12"}, {"2026-13"});
  check("gMonthDay", {"--02-29"}, {"--02-30"});
  check("gDay", {"---31"}, {"---32"});
  check("gMonth", {"--12"}, {"--13"});
  check("hexBinary", {"", "0aFF"}, {"0", "0g"});
  check("base64Binary", {"", "YWJj", "YWI=", "YQ==", "YW Jj"}, {"YWJ", "Y===", "YR==", "YW=j"});
  check("NCName", {"a-b.c", "_x"}, {"a:b", "1a", ""});
  check("language", {"fr", "en-US", "zh-Hant-TW"}, {"", "-fr", "toolonglang"});
  check("NMTOKENS", {"a b", " 1 "}, {"a,b"});
  anch::ut::assertThat(refused(validatorOf("", "type=\"xs:NMTOKENS\""), v(" "), ErrorCode::CONSTRAINT_VIOLATION, "/v"),
		       "Empty NMTOKENS");
  check("QName", {"xs:string", "a"}, {"a:b:c", ":a"});

  // Facets and white spaces
  const Validator code = validatorOf(R"(<xs:simpleType name="code"><xs:restriction base="xs:normalizedString">
<xs:length value="3"/><xs:pattern value="[A-Z]+"/><xs:pattern value="\d+"/></xs:restriction></xs:simpleType>)",
				     "type=\"code\"");
  code.validate(v("ABC"));
  code.validate(v("123"));
  anch::ut::assertThat(refused(code, v("A1B"), ErrorCode::CONSTRAINT_VIOLATION, "/v"), "Patterns");
  anch::ut::assertThat(refused(code, v("AB"), ErrorCode::CONSTRAINT_VIOLATION, "/v"), "Length");
  const Validator utf8 = validatorOf(R"(<xs:simpleType name="s"><xs:restriction base="xs:string">
<xs:maxLength value="2"/></xs:restriction></xs:simpleType>)", "type=\"s\"");
  utf8.validate(v("\xc3\xa9\xc3\xa9")); // "éé": 2 characters
  const Validator range = validatorOf(R"(<xs:simpleType name="r"><xs:restriction base="xs:double">
<xs:minInclusive value="-1"/><xs:maxExclusive value="INF"/></xs:restriction></xs:simpleType>)", "type=\"r\"");
  range.validate(v("-1"));
  range.validate(v("1e308"));
  anch::ut::assertThat(refused(range, v("INF"), ErrorCode::CONSTRAINT_VIOLATION, "/v"), "maxExclusive INF");
  anch::ut::assertThat(refused(range, v("NaN"), ErrorCode::CONSTRAINT_VIOLATION, "/v"), "NaN bounds");
  const Validator digits = validatorOf(R"(<xs:simpleType name="d"><xs:restriction base="xs:decimal">
<xs:enumeration value="1.0"/><xs:enumeration value="2"/></xs:restriction></xs:simpleType>)", "type=\"d\"");
  digits.validate(v("1"));
  digits.validate(v("2.000"));
  anch::ut::assertThat(refused(digits, v("3"), ErrorCode::CONSTRAINT_VIOLATION, "/v"), "Decimal enumeration");

  // Any type, empty content, fixed element
  const Validator any = validatorOf("", "");
  any.validate(v("<a x=\"1\"><b/>text</a>"));
  const Validator empty = validatorOf("", "><xs:complexType/></xs:element><xs:element name=\"w\"");
  empty.validate("<v/>");
  anch::ut::assertThat(refused(empty, v(" "), ErrorCode::INVALID_FORMAT, "/v"), "Empty content");
  const Validator fixed = validatorOf("", "type=\"xs:token\" fixed=\"a b\"");
  fixed.validate(v(" a  b "));
  fixed.validate("<v/>");
  anch::ut::assertThat(refused(fixed, v("ab"), ErrorCode::CONSTRAINT_VIOLATION, "/v"), "Fixed element");
  anch::ut::assertThat(refused(fixed, "<v xsi:type=\"xs:string\" xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\"/>",
			       ErrorCode::UNEXPECTED_FIELD, "/v/@type"), "xsi:type");
}

void
testSchemaErrors() {
  const auto error = [](std::string_view declarations, std::string_view root, std::string_view expected) {
    try {
      validatorOf(declarations, root);
    } catch(const anch::xsd::SchemaError& error) {
      return std::string_view(error.what()).find(expected) != std::string_view::npos;
    }
    return false;
  };
  anch::ut::assertThat(error("", "type=\"missing\"", "simple type missing is not found"), "Unresolved type");
  anch::ut::assertThat(error("", "ref=\"missing\"", ""), "Unresolved element");
  anch::ut::assertThat(error(R"(<xs:simpleType name="s"><xs:restriction base="xs:boolean"><xs:maxLength value="1"/>
</xs:restriction></xs:simpleType>)", "type=\"s\"", "length facets do not apply"), "Length of a boolean");
  anch::ut::assertThat(error(R"(<xs:simpleType name="s"><xs:restriction base="xs:string"><xs:pattern value="[a"/>
</xs:restriction></xs:simpleType>)", "type=\"s\"", "pattern"), "Invalid pattern");
  anch::ut::assertThat(error(R"(<xs:simpleType name="s"><xs:restriction base="s"/></xs:simpleType>)", "type=\"s\"",
			     "derives from itself"), "Simple type cycle");
  anch::ut::assertThat(error(R"(<xs:complexType name="c"><xs:complexContent><xs:extension base="c"/></xs:complexContent>
</xs:complexType>)", "type=\"c\"", "derives from itself"), "Complex type cycle");
  anch::ut::assertThat(error("", "type=\"xs:int\" default=\"a\"", "invalid value constraint"), "Invalid default");
  // Recursion through the content is valid
  const Validator tree = validatorOf(R"(<xs:complexType name="n"><xs:sequence>
<xs:element name="n" type="n" minOccurs="0" maxOccurs="unbounded"/></xs:sequence></xs:complexType>)",
				     "type=\"n\"");
  tree.validate("<v><n><n/><n><n/></n></n></v>");
}

void
testNames() {
  // Elements and attributes named by anch::xml::name in the schema
  const anch::xsd::SchemaSet schemas = anch::xsd::generate<Book>().schemas;
  const std::string schema = anch::xsd::write(*schemas.find(""));
  for(std::string_view part : {R"(<xs:element name="label" type="xs:string"/>)", R"(<xs:element name="photoUrls" minOccurs="0">)",
			       R"(<xs:element name="photoUrl" type="xs:string" minOccurs="0" maxOccurs="unbounded"/>)",
			       R"(<xs:element name="tag" type="xs:string" minOccurs="0" maxOccurs="unbounded"/>)",
			       R"(<xs:attribute name="id" type="xs:int" use="required"/>)"}) {
    anch::ut::assertThat(schema.find(part) != std::string::npos, "'{}' not found in: {}", part, schema);
  }
  // Documents written by the mapping are valid, documents with the names of the fields are not
  const Validator validator(schemas);
  validator.validate(anch::xml::serialize(Book{7, "Dune", {"a.png"}, {"sf"}}));
  anch::ut::assertThat(refused(validator, R"(<book id="7"><title>Dune</title></book>)", ErrorCode::MISSING_FIELD,
			       "/book/label"), "Name of the field");
  anch::ut::assertThat(refused(validator, R"(<book identifier="7"><label>Dune</label></book>)",
			       ErrorCode::UNEXPECTED_FIELD, "/book/@identifier"), "Name of the attribute field");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH XML schemas validation unit tests")
    .description("Test AnCH XML schemas validator")
    .add("generated", testGenerated)
    .add("names", testNames)
    .add("generated-errors", testGeneratedErrors)
    .add("hand-written", testHandWritten)
    .add("builtins", testBuiltins)
    .add("schema-errors", testSchemaErrors)
    ;
}

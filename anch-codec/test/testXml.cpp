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
#include "codec/all.hpp"

#include <algorithm>
#include <cstdint>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::codec::Available;
using anch::codec::MediaType;
using anch::codec::Side;
using anch::codec::Xml;
using anch::codec::XmlText;

namespace {

  struct Pet {
    uint64_t id = 0;
    std::string name;
  };

  struct Undeclared {
    int value = 0;
  };

}

template<>
struct anch::Mapping<Pet> {
  static void
  registerObject(anch::ObjectMapper<Pet> auto& mapper) {
    mapper
      .registerField("id", &Pet::id, anch::xml::attribute, anch::val::required)
      .registerField("name", &Pet::name, anch::val::minLength(1));
  }
};

template<>
struct anch::xml::Element<Pet> {
  static constexpr std::string_view name = "pet";
};

template<>
struct anch::Mapping<Undeclared> {
  static void
  registerObject(anch::ObjectMapper<Undeclared> auto& mapper) {
    mapper.registerField("value", &Undeclared::value);
  }
};

// Xml handles objects with their root element, and collections and maps of them
static_assert(anch::codec::Serializer<Xml, Pet> && anch::codec::Deserializer<Xml, Pet>
	      && anch::codec::Serializer<Xml, std::vector<Pet>> && anch::codec::Deserializer<Xml, std::map<std::string, Pet>>
	      && anch::codec::Serializer<XmlText, Pet> && anch::codec::Deserializer<XmlText, std::vector<Pet>>);
static_assert(!anch::codec::Serializer<Xml, Undeclared> && !anch::codec::Serializer<Xml, int>
	      && !anch::codec::Deserializer<XmlText, std::string>);

void
testNegotiation() {
  const Pet pet{1, "Rex"};
  std::ostringstream xml;
  auto type = Available::serialize(pet, xml, MediaType::parseAccept("application/xml, application/json;q=0.5"),
				   Side::SERVER);
  anch::ut::assertThat(type && type->essence() == "application/xml"
		       && xml.str() == "<?xml version=\"1.0\" encoding=\"UTF-8\"?><pet id=\"1\"><name>Rex</name></pet>",
		       "XML expected: '{}'", xml.str());
  std::ostringstream text;
  type = Available::serialize(std::vector<Pet>{pet}, text, MediaType::parseAccept("text/xml"), Side::SERVER);
  anch::ut::assertThat(type && type->essence() == "text/xml" && text.str().find("<items><pet id=\"1\">") != std::string::npos,
		       "text/xml expected: '{}'", text.str());
  // JSON is preferred without Accept
  std::ostringstream json;
  type = Available::serialize(pet, json, {}, Side::SERVER);
  anch::ut::assertThat(type && type->essence() == "application/json", "Json is the first codec");
  // An object without root element is not XML
  std::ostringstream undeclared;
  type = Available::serialize(Undeclared{}, undeclared, MediaType::parseAccept("application/xml"), Side::SERVER);
  anch::ut::assertThat(!type, "No XML codec for an object without root element");
  // Reading
  Pet read;
  std::istringstream input("<pet id=\"3\"><name>Félix</name></pet>");
  anch::ut::assertThat(Available::deserialize(read, input, *MediaType::parse("application/xml; charset=utf-8"),
					      Side::SERVER) && read.id == 3 && read.name == "Félix", "XML reading");
  std::vector<Pet> pets;
  std::istringstream items("<items><pet id=\"4\"><name>Médor</name></pet></items>");
  anch::ut::assertThat(Available::deserialize(pets, items, *MediaType::parse("text/xml"), Side::SERVER)
		       && pets.size() == 1 && pets[0].id == 4, "text/xml reading");
}

void
testSides() {
  // SERVER checks read objects and refuses unknown fields, CLIENT checks written objects and ignores unknown fields
  auto readFails = [](Side side, const std::string& body) {
    Pet pet;
    std::istringstream input(body);
    try {
      Xml::deserialize(pet, input, side);
    } catch(const anch::xml::MappingError&) {
      return true;
    }
    return false;
  };
  const std::string empty = "<pet id=\"1\"><name></name></pet>";
  const std::string unknown = "<pet id=\"1\" age=\"3\"><name>Rex</name><color>brown</color></pet>";
  anch::ut::assertThat(readFails(Side::SERVER, empty) && !readFails(Side::CLIENT, empty),
		       "Constraints checked on SERVER reading");
  anch::ut::assertThat(readFails(Side::SERVER, unknown) && !readFails(Side::CLIENT, unknown),
		       "Unknown fields ignored on CLIENT reading");
  std::ostringstream out;
  bool raised = false;
  try {
    Xml::serialize(Pet{1, ""}, out, Side::CLIENT);
  } catch(const anch::xml::MappingError& error) {
    raised = error.getPath() == "/pet/name";
  }
  anch::ut::assertThat(raised, "Constraints checked on CLIENT writing");
  std::ostringstream server;
  Xml::serialize(Pet{1, ""}, server, Side::SERVER);
  anch::ut::assertThat(!server.str().empty(), "Constraints not checked on SERVER writing");
  anch::ut::assertThat(Xml::options(Side::CLIENT).deserialize_ignore_unknown_field
		       && Xml::options(Side::SERVER).max_payload == 2 * 1024 * 1024, "Side options");
}

void
testTooLarge() {
  const std::size_t previous = Xml::options(Side::SERVER).max_payload;
  Xml::options(Side::SERVER).max_payload = 16;
  Pet pet;
  std::istringstream large("<pet id=\"1\"><name>Rex the very large dog</name></pet>");
  bool raised = false;
  try {
    XmlText::deserialize(pet, large, Side::SERVER);
  } catch(const anch::codec::ContentTooLarge&) {
    raised = true;
  }
  Xml::options(Side::SERVER).max_payload = previous;
  anch::ut::assertThat(raised, "PAYLOAD_TOO_LARGE has to be translated into ContentTooLarge (text/xml shares the options)");
}

void
testMediaTypes() {
  const std::vector<anch::codec::MediaType> types = anch::codec::Available::mediaTypes();
  for(const std::string_view expected : {"application/xml", "text/xml"}) {
    anch::ut::assertThat(std::any_of(types.begin(), types.end(), [expected](const anch::codec::MediaType& type) {
      return type.essence() == expected;
    }), "{} codec expected in Available", expected);
  }
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH codec XML unit tests")
    .description("Test AnCH codec XML plugin")
    .add("negotiation", testNegotiation)
    .add("sides", testSides)
    .add("too-large", testTooLarge)
    .add("media-types", testMediaTypes)
    ;
}

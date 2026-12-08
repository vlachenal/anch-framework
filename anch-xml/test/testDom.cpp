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
#include "xml/dom.hpp"
#include "xml/mappingError.hpp"

#include <algorithm>
#include <iterator>
#include <optional>
#include <ranges>
#include <sstream>
#include <string>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::xml::ErrorCode;
using anch::xml::MappingError;
using anch::xml::MappingOptions;
using anch::xml::dom::Comment;
using anch::xml::dom::Document;
using anch::xml::dom::Element;
using anch::xml::dom::Node;
using anch::xml::dom::ProcessingInstruction;
using anch::xml::dom::Text;

namespace {

  const std::string PETS =
    "<?xml version=\"1.0\"?>\n"
    "<!-- pets -->\n"
    "<?style href=\"pets.css\"?>\n"
    "<pets xmlns=\"urn:pets\" xmlns:x=\"urn:x\" x:version=\"2\">\n"
    "  <pet id=\"1\">Rex <![CDATA[& <Médor>]]></pet>\n"
    "  <!-- second -->\n"
    "  <pet id=\"2\" xml:lang=\"fr\"><name>Félix</name><x:tag>cat</x:tag></pet>\n"
    "  <empty>  </empty>\n"
    "</pets>\n"
    "<!-- end -->";

  template<typename F>
  std::optional<MappingError>
  error(F function) {
    try {
      function();
    } catch(const MappingError& err) {
      return err;
    }
    return std::nullopt;
  }

}

void
testParse() {
  const Document document = anch::xml::dom::parse(PETS);
  const Element& root = document.root();
  anch::ut::assertThat(root.local() == "pets" && root.uri() == "urn:pets" && root.prefix().empty(), "Root: {}",
		       root.qualifiedName());
  anch::ut::assertThat(root.namespaces().size() == 2 && root.namespaces()[1].prefix == "x"
		       && root.namespaces()[1].uri == "urn:x", "Root namespace declarations");
  anch::ut::assertThat(root.attribute("version", "urn:x") == "2" && !root.attribute("version")
		       && root.attributes().size() == 1 && root.attributes()[0].prefix == "x", "Root attributes");
  anch::ut::assertThat(document.prolog().size() == 2
		       && std::get<Comment>(document.prolog()[0]).value == " pets "
		       && std::get<ProcessingInstruction>(document.prolog()[1]).target == "style"
		       && std::get<ProcessingInstruction>(document.prolog()[1]).data == "href=\"pets.css\""
		       && document.epilog().size() == 1 && std::get<Comment>(document.epilog()[0]).value == " end ",
		       "Prolog and epilog");
  // Indentation removed, comment kept
  anch::ut::assertThat(root.children().size() == 4 && root.children()[0].element() != nullptr
		       && std::holds_alternative<Comment>(root.children()[1]), "Root children: {}", root.children().size());
  auto pets = root.elements("pet", "urn:pets");
  anch::ut::assertThat(std::ranges::distance(pets) == 2, "Two pets");
  const Element& first = pets.front();
  anch::ut::assertThat(first.attribute("id") == "1" && first.children().size() == 1
		       && first.children()[0].text()->value == "Rex & <Médor>", "First pet: '{}'", first.text());
  const Element* second = &*std::ranges::next(pets.begin());
  anch::ut::assertThat(second->attribute("lang", "http://www.w3.org/XML/1998/namespace") == "fr"
		       && second->text() == "Félixcat"
		       && second->firstElement("tag", "urn:x") != nullptr
		       && second->firstElement("tag", "urn:x")->prefix() == "x"
		       && second->firstElement("tag") == nullptr, "Second pet: '{}'", second->text());
  // Text of an element without child elements is kept
  const Element* empty = root.firstElement("empty", "urn:pets");
  anch::ut::assertThat(empty != nullptr && empty->text() == "  ", "White spaces kept without child elements");
  anch::ut::assertThat(std::ranges::distance(root.elements()) == 3, "Root elements");
  // Mixed content kept, indentation around comments removed
  const Document mixed = anch::xml::dom::parse("<p>Hello <b>you</b> <i>all</i><c>\n  <!--x-->\n</c></p>");
  anch::ut::assertThat(mixed.root().children().size() == 5 && mixed.root().children()[2].text()->value == " "
		       && mixed.root().firstElement("c")->children().size() == 1, "Mixed content");
}

void
testWhitespace() {
  MappingOptions options;
  options.dom_whitespace = true;
  const Document document = anch::xml::dom::parse(PETS, options);
  anch::ut::assertThat(document.root().children().size() == 9
		       && document.root().children()[0].text() != nullptr, "Indentation kept: {} children",
		       document.root().children().size());
}

void
testRoundTrip() {
  for(uint16_t indentation : {uint16_t(0), uint16_t(2)}) {
    MappingOptions options;
    options.prettify_nbs = indentation;
    const Document document = anch::xml::dom::parse(PETS);
    const std::string written = anch::xml::dom::serialize(document, options);
    const Document read = anch::xml::dom::parse(written);
    anch::ut::assertThat(read == document, "Round trip with indentation {}: {}", indentation, written);
  }
  const std::string compact = "<a xmlns=\"urn:a\"><b xmlns=\"\" c=\"1\"><!--x-->t<?p d?></b></a>";
  const std::string written = anch::xml::dom::serialize(anch::xml::dom::parse(compact));
  const std::string expected = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>" + compact;
  anch::ut::assertThat(written == expected, "'{}' expected, '{}' found", expected, written);
}

void
testBuild() {
  Element pets("pets", "urn:pets");
  Element& pet = pets.appendElement("pet", "urn:pets");
  pet.setAttribute("id", "1")
    .setAttribute("checked", "true", "urn:audit") // prefix chosen when the document is written
    .appendText("Rex");
  pets.appendComment(" more to come ");
  Document document(std::move(pets));
  document.declaration(false);
  const std::string written = anch::xml::dom::serialize(document);
  const std::string expected = "<pets xmlns=\"urn:pets\"><pet id=\"1\" xmlns:ns1=\"urn:audit\" ns1:checked=\"true\">Rex"
    "</pet><!-- more to come --></pets>";
  anch::ut::assertThat(written == expected, "'{}' expected, '{}' found", expected, written);
  // Prefixed names declared once, in scope
  Element root("root", "urn:r", "r");
  Element& child = root.appendElement("child", "urn:r", "r");
  child.setAttribute("a", "1", "urn:r");
  child.appendElement("other", "urn:o", "o").setAttribute("b", "2", "urn:o", "o");
  std::ostringstream out;
  anch::xml::dom::serialize(root, out);
  const std::string fragment = "<r:root xmlns:r=\"urn:r\"><r:child r:a=\"1\"><o:other xmlns:o=\"urn:o\" o:b=\"2\"/>"
    "</r:child></r:root>";
  anch::ut::assertThat(out.str() == fragment, "'{}' expected, '{}' found", fragment, out.str());
  // Modifications
  Element element("e");
  element.setAttribute("a", "1").setAttribute("a", "2").declareNamespace("p", "urn:1").declareNamespace("p", "urn:2");
  element.appendText("x").appendText("y").appendText("z", true);
  anch::ut::assertThat(element.attributes().size() == 1 && element.attribute("a") == "2"
		       && element.namespaces().size() == 1 && element.namespaces()[0].uri == "urn:2"
		       && element.children().size() == 2 && element.text() == "xyz", "Replaced values, merged texts");
  anch::ut::assertThat(element.removeAttribute("a") && !element.removeAttribute("a") && element.attributes().empty(),
		       "Attribute removed");
  Element* found = root.firstElement("child", "urn:r");
  anch::ut::assertThat(found != nullptr && found == root.children()[0].element(), "Modifiable first element");
}

void
testErrors() {
  auto refused = [](const Element& element) {
    std::ostringstream out;
    return error([&]() { anch::xml::dom::serialize(element, out); }).has_value();
  };
  anch::ut::assertTrue(refused(Element("a", "", "p")), "Element prefix without namespace");
  anch::ut::assertTrue(refused(Element("a").setAttribute("b", "1", "", "p")), "Attribute prefix without namespace");
  anch::ut::assertTrue(refused(Element("a", "urn:1", "p").setAttribute("b", "1", "urn:2", "p")),
		       "Prefix bound to two namespaces");
  anch::ut::assertTrue(refused(Element("a").setAttribute("xmlns", "urn:a")), "Namespace declaration as attribute");
  anch::ut::assertTrue(refused(Element("a").appendComment("a--b")), "Invalid comment");
  anch::ut::assertTrue(refused(Element("a").appendProcessingInstruction("xml", "")), "Invalid target");
  anch::ut::assertTrue(refused(Element("a b")), "Invalid name");
  std::optional<MappingError> err = error([]() { anch::xml::dom::parse("<a>\n<b></a>"); });
  anch::ut::assertThat(err && err->getErrorCode() == ErrorCode::INVALID_FORMAT && err->getLine() == 2,
		       "Invalid document: {}", err ? err->what() : "none");
  MappingOptions options;
  options.max_depth = 2;
  err = error([&]() { anch::xml::dom::parse("<a><b><c/></b></a>", options); });
  anch::ut::assertThat(err && err->getErrorCode() == ErrorCode::POTENTIAL_OVERFLOW, "Depth limit");
  std::istringstream input("<!DOCTYPE a><a/>");
  err = error([&]() { anch::xml::dom::parse(input); });
  anch::ut::assertThat(err.has_value(), "DTD refused");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH XML DOM unit tests")
    .description("Test AnCH XML DOM: parsing, building, writing")
    .add("parse", testParse)
    .add("whitespace", testWhitespace)
    .add("round-trip", testRoundTrip)
    .add("build", testBuild)
    .add("errors", testErrors)
    ;
}

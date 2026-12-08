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
#include "xml/readerContext.hpp"
#include "xml/writerContext.hpp"

#include <sstream>
#include <stdexcept>
#include <string>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::xml::ErrorCode;
using anch::xml::EventType;
using anch::xml::MappingError;
using anch::xml::MappingOptions;
using anch::xml::ReaderContext;
using anch::xml::WriterContext;

namespace {

  template<typename F>
  bool
  refused(F function) {
    try {
      function();
    } catch(const MappingError& error) {
      return error.getErrorCode() == ErrorCode::INVALID_FORMAT;
    }
    return false;
  }

  template<typename F>
  bool
  misused(F function) {
    try {
      function();
    } catch(const std::logic_error&) {
      return true;
    }
    return false;
  }

}

void
testWrite() {
  std::ostringstream out;
  WriterContext writer(out);
  writer.declaration();
  writer.startElement("p:pet");
  writer.namespaceDeclaration("p", "urn:pets");
  writer.namespaceDeclaration("", "urn:default");
  writer.attribute("id", "1");
  writer.attribute("p:note", "a<b & \"c\"\t\n\r'");
  writer.startElement("name");
  writer.text("R&D <x> ]]> \"'\r\n");
  writer.endElement();
  writer.startElement("empty");
  writer.endElement();
  writer.startElement("code");
  writer.cdata("<a>]]>b");
  writer.end();
  const std::string expected = R"(<?xml version="1.0" encoding="UTF-8"?><p:pet xmlns:p="urn:pets" xmlns="urn:default" id="1" )"
    R"(p:note="a&lt;b &amp; &quot;c&quot;&#9;&#10;&#13;'"><name>R&amp;D &lt;x&gt; ]]&gt; "'&#13;)" "\n"
    R"(</name><empty/><code><![CDATA[<a>]]]]><![CDATA[>b]]></code></p:pet>)";
  anch::ut::assertThat(out.str() == expected, "Unexpected XML:\n{}\n{}", out.str(), expected);
  // Read again
  std::istringstream input(out.str());
  ReaderContext reader(input);
  reader.next();
  anch::ut::assertTrue(reader.name().uri == "urn:pets" && reader.attribute("note", "urn:pets") == "a<b & \"c\"\t\n\r'",
		       "Attribute value round trip");
  reader.next();
  reader.next();
  anch::ut::assertThat(reader.text() == "R&D <x> ]]> \"'\r\n", "Text round trip: '{}'", reader.text());
  reader.next();
  reader.next();
  reader.next();
  reader.next();
  reader.next();
  anch::ut::assertThat(reader.text() == "<a>]]>b", "CDATA round trip: '{}'", reader.text());
}

void
testIndent() {
  MappingOptions options;
  options.prettify_nbs = 2;
  std::ostringstream out;
  WriterContext writer(out, options);
  writer.declaration();
  writer.startElement("a");
  writer.startElement("b");
  writer.text("x");
  writer.endElement();
  writer.startElement("c");
  writer.startElement("d");
  writer.endElement();
  writer.endElement();
  writer.startElement("m");
  writer.text("t");
  writer.startElement("e");
  writer.endElement();
  writer.endElement();
  writer.end();
  const std::string expected = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<a>\n  <b>x</b>\n  <c>\n    <d/>\n  </c>\n"
    "  <m>t<e/></m>\n</a>\n";
  anch::ut::assertThat(out.str() == expected, "Unexpected XML:\n{}", out.str());
}

void
testMarkup() {
  MappingOptions options;
  options.prettify_nbs = 2;
  std::ostringstream out;
  WriterContext writer(out, options);
  writer.declaration();
  writer.comment(" c ");
  writer.startElement("a");
  writer.processingInstruction("p", "d");
  writer.startElement("b");
  writer.text("x");
  writer.comment("y");
  writer.endElement();
  writer.endElement();
  writer.processingInstruction("q");
  const std::string expected = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!-- c -->\n<a>\n  <?p d?>\n  <b>x<!--y--></b>\n"
    "</a>\n<?q?>\n";
  anch::ut::assertThat(out.str() == expected, "Unexpected XML:\n{}", out.str());
  std::ostringstream invalid;
  WriterContext errors(invalid);
  anch::ut::assertTrue(refused([&errors]() { errors.comment("a--b"); }), "'--' in a comment");
  anch::ut::assertTrue(refused([&errors]() { errors.comment("a-"); }), "Comment ending with '-'");
  anch::ut::assertTrue(refused([&errors]() { errors.processingInstruction("XmL"); }), "Reserved target");
  anch::ut::assertTrue(refused([&errors]() { errors.processingInstruction("a:b"); }), "Target with colon");
  anch::ut::assertTrue(refused([&errors]() { errors.processingInstruction("p", "a?>"); }), "'?>' in data");
  anch::ut::assertTrue(refused([&errors]() { errors.processingInstruction("p", " a"); }), "Leading white space");
  anch::ut::assertThat(invalid.str().empty(), "Nothing written: {}", invalid.str());
}

void
testErrors() {
  std::ostringstream out;
  WriterContext writer(out);
  anch::ut::assertTrue(refused([&writer]() { writer.startElement("1a"); }), "Invalid element name");
  anch::ut::assertTrue(refused([&writer]() { writer.startElement("a:b:c"); }), "Invalid qualified name");
  anch::ut::assertTrue(misused([&writer]() { writer.text("x"); }), "Text outside of an element");
  writer.startElement("a");
  anch::ut::assertTrue(refused([&writer]() { writer.attribute("x y", "1"); }), "Invalid attribute name");
  anch::ut::assertTrue(refused([&writer]() { writer.attribute("x", "\x01"); }), "Invalid character");
  anch::ut::assertTrue(refused([&writer]() { writer.namespaceDeclaration("p", ""); }), "Prefix undeclaration");
  anch::ut::assertTrue(refused([&writer]() { writer.text("\xC3"); }), "Invalid UTF-8");
  anch::ut::assertTrue(refused([&writer]() { writer.cdata(std::string("\0", 1)); }), "NUL character");
  writer.text("x");
  anch::ut::assertTrue(misused([&writer]() { writer.attribute("x", "1"); }), "Attribute after content");
  anch::ut::assertTrue(misused([&writer]() { writer.declaration(); }), "Declaration after the root element start");
  writer.endElement();
  anch::ut::assertTrue(misused([&writer]() { writer.endElement(); }), "No element to end");
  anch::ut::assertTrue(misused([&writer]() { writer.startElement("b"); }), "Second root element");
  anch::ut::assertThat(out.str() == "<a>x</a>", "Unexpected XML {}", out.str());
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH XML writer context unit tests")
    .description("Test AnCH XML writer context: escaping, indentation, errors")
    .add("write", testWrite)
    .add("indent", testIndent)
    .add("markup", testMarkup)
    .add("errors", testErrors)
    ;
}

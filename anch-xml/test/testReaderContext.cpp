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

#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::xml::ErrorCode;
using anch::xml::EventType;
using anch::xml::MappingError;
using anch::xml::MappingOptions;
using anch::xml::ReaderContext;

namespace {

  /*!
   * Events of a document as text: start '<{uri}prefix:local a=v ...>', end '</local>', text '"text"', comment
   * '<!--text-->', processing instruction '<?target data?>'
   */
  std::string
  events(const std::string& xml, const MappingOptions& options = MappingOptions()) {
    std::istringstream input(xml);
    ReaderContext reader(input, options);
    std::string res;
    while(true) {
      switch(reader.next()) {
      case EventType::START_ELEMENT:
	res += '<';
	if(!reader.name().uri.empty()) {
	  res += '{' + std::string(reader.name().uri) + '}';
	}
	if(!reader.name().prefix.empty()) {
	  res += std::string(reader.name().prefix) + ':';
	}
	res += reader.name().local;
	for(const anch::xml::Attribute& attribute : reader.attributes()) {
	  res += ' ';
	  if(!attribute.name.uri.empty()) {
	    res += '{' + std::string(attribute.name.uri) + '}';
	  }
	  res += std::string(attribute.name.local) + '=' + std::string(attribute.value);
	}
	res += '>';
	break;
      case EventType::END_ELEMENT:
	res += "</" + std::string(reader.name().local) + '>';
	break;
      case EventType::TEXT:
	res += '"' + std::string(reader.text()) + '"';
	break;
      case EventType::COMMENT:
	res += "<!--" + std::string(reader.text()) + "-->";
	break;
      case EventType::PROCESSING_INSTRUCTION:
	res += "<?" + std::string(reader.name().local) + (reader.text().empty() ? "" : " ") + std::string(reader.text())
	  + "?>";
	break;
      case EventType::END_DOCUMENT:
	return res;
      }
    }
  }

  /*!
   * Error of a document
   */
  std::optional<MappingError>
  error(const std::string& xml, const MappingOptions& options = MappingOptions()) {
    try {
      events(xml, options);
    } catch(const MappingError& err) {
      return err;
    }
    return std::nullopt;
  }

  void
  expect(const std::string& xml, const std::string& expected, const MappingOptions& options = MappingOptions()) {
    std::string found;
    try {
      found = events(xml, options);
    } catch(const MappingError& err) {
      anch::ut::assertThat(false, "Unexpected error for '{}': {}", xml, err.what());
    }
    anch::ut::assertThat(found == expected, "'{}': '{}' expected, '{}' found", xml, expected, found);
  }

  void
  refuse(const std::string& xml, ErrorCode code = ErrorCode::INVALID_FORMAT,
	 const MappingOptions& options = MappingOptions()) {
    std::optional<MappingError> err = error(xml, options);
    anch::ut::assertThat(err.has_value(), "'{}' should be refused", xml);
    anch::ut::assertThat(err->getErrorCode() == code, "'{}': unexpected error code ({})", xml, err->what());
  }

}

void
testElements() {
  expect("<a/>", "<a></a>");
  expect("<a></a>", "<a></a>");
  expect("<a><b>x</b><c/>y</a>", "<a><b>\"x\"</b><c></c>\"y\"</a>");
  expect("<a\n>\n  <b >t</b\t>\n</a>", "<a>\"\n  \"<b>\"t\"</b>\"\n\"</a>");
  expect("<é.x-1 _y='1'/>", "<é.x-1 _y=1></é.x-1>");
  refuse("<a>");
  refuse("<a></b>");
  refuse("<a/><b/>");
  refuse("<a/>text");
  refuse("text<a/>");
  refuse("");
  refuse("<1a/>");
  refuse("<a b/>");
  refuse("<a b='1'c='2'/>");
  refuse("<a></a");
}

void
testProlog() {
  expect("<?xml version=\"1.0\"?><a/>", "<a></a>");
  expect("<?xml version='1.0' encoding='utf-8' standalone='yes' ?>\n<!-- c --><?pi data?><a/><!-- end -->\n",
	 "<a></a>");
  expect("\xEF\xBB\xBF<a/>", "<a></a>");
  refuse("<?xml version=\"1.1\"?><a/>");
  refuse("<?xml version=\"1.0\" encoding=\"ISO-8859-1\"?><a/>");
  refuse("<?xml encoding=\"UTF-8\"?><a/>");
  refuse(" <?xml version=\"1.0\"?><a/>");
  refuse("<a/><?xml version=\"1.0\"?>");
  refuse(std::string("\xFF\xFE<\0a\0/\0>\0", 10));
  refuse("<!DOCTYPE a><a/>");
  refuse("<!DOCTYPE a [<!ENTITY x \"x\">]><a>&x;</a>");
  refuse("<!DOCTYPE lol [<!ENTITY lol \"lol\"><!ENTITY lol2 \"&lol;&lol;\">]><a>&lol2;</a>");
  refuse("<!DOCTYPE a SYSTEM \"file:///etc/passwd\"><a/>");
  refuse("<a><!DOCTYPE a></a>");
}

void
testText() {
  expect("<a>&lt;&gt;&amp;&apos;&quot;&#65;&#x42;&#x1F600;</a>", "<a>\"<>&'\"AB\xF0\x9F\x98\x80\"</a>");
  expect("<a><![CDATA[<b>&amp;]]]]>x</a>", "<a>\"<b>&amp;]]x\"</a>");
  expect("<a>x<!-- c -->y<?p?>z</a>", "<a>\"xyz\"</a>");
  expect("<a>1\r\n2\r3\n</a>", "<a>\"1\n2\n3\n\"</a>");
  expect("<a>]]&gt; ] ]></a>", "<a>\"]]> ] ]>\"</a>");
  refuse("<a>&unknown;</a>");
  refuse("<a>&amp</a>");
  refuse("<a>&#0;</a>");
  refuse("<a>&#xD800;</a>");
  refuse("<a>&#x110000;</a>");
  refuse("<a>&#;</a>");
  refuse("<a>&#x;</a>");
  refuse("<a>]]></a>");
  refuse("<a><!-- a -- b --></a>");
  refuse("<a><!-- a ---></a>");
  refuse("<a><![CDATA[x</a>");
  refuse("<a><?xml version='1.0'?></a>");
  refuse("<a>\x01</a>");
  refuse("<a>\xC0\xAF</a>");
  refuse("<a>\xED\xA0\x80</a>");
  refuse("<a>\xEF\xBF\xBE</a>");
  refuse("<a>\xE2\x82</a>");
}

void
testAttributes() {
  expect("<a x=\"1\" y='2' z=\"&lt;&#9;\t\n'\"/>", "<a x=1 y=2 z=<\t  '></a>");
  expect("<a x = \"a&#10;b\"/>", "<a x=a\nb></a>");
  refuse("<a x=\"1\" x=\"2\"/>");
  refuse("<a x=1/>");
  refuse("<a x=\"<\"/>");
  refuse("<a x=\"1/>");
  refuse("<a x/>");
}

void
testNamespaces() {
  expect("<a xmlns=\"urn:a\"><b/></a>", "<{urn:a}a><{urn:a}b></b></a>");
  expect("<p:a xmlns:p=\"urn:p\" p:x=\"1\" y=\"2\"><p:b/><c/></p:a>",
	 "<{urn:p}p:a {urn:p}x=1 y=2><{urn:p}p:b></b><c></c></a>");
  expect("<a xmlns=\"urn:a\"><b xmlns=\"\"/></a>", "<{urn:a}a><b></b></a>");
  expect("<p:a xmlns:p=\"urn:1\"><p:b xmlns:p=\"urn:2\"/><p:c/></p:a>",
	 "<{urn:1}p:a><{urn:2}p:b></b><{urn:1}p:c></c></a>");
  expect("<a xml:lang=\"fr\"/>", "<a {http://www.w3.org/XML/1998/namespace}lang=fr></a>");
  expect("<a xmlns:p=\"urn:p\" xmlns:q=\"urn:p\" p:x=\"1\"/>", "<a {urn:p}x=1></a>");
  refuse("<p:a/>");
  refuse("<a p:x=\"1\"/>");
  refuse("<a xmlns:p=\"urn:p\" xmlns:q=\"urn:p\" p:x=\"1\" q:x=\"2\"/>");
  refuse("<a xmlns:p=\"\"/>");
  refuse("<a xmlns:xml=\"urn:x\"/>");
  refuse("<a xmlns:x=\"http://www.w3.org/XML/1998/namespace\"/>");
  refuse("<a xmlns:xmlns=\"urn:x\"/>");
  refuse("<a xmlns=\"http://www.w3.org/2000/xmlns/\"/>");
  refuse("<xmlns:a/>");
  refuse("<a:b:c/>");
  refuse("<:a/>");
  refuse("<a: />");
  refuse("<p:a xmlns:p=\"urn:p\"></p:a><p:b/>");
  refuse("<a><p:b xmlns:p=\"urn:p\"/><p:c/></a>");
}

void
testLimits() {
  MappingOptions options;
  options.max_depth = 2;
  anch::ut::assertTrue(!error("<a><b/></a>", options), "Depth 2 is accepted");
  refuse("<a><b><c/></b></a>", ErrorCode::POTENTIAL_OVERFLOW, options);
  options = MappingOptions();
  options.max_attributes = 2;
  refuse("<a x='1' y='2' z='3'/>", ErrorCode::POTENTIAL_OVERFLOW, options);
  options = MappingOptions();
  options.max_name_size = 3;
  refuse("<abcd/>", ErrorCode::POTENTIAL_OVERFLOW, options);
  options = MappingOptions();
  options.max_text_size = 3;
  anch::ut::assertTrue(!error("<a x='123'>123</a>", options), "Texts of the maximum size are accepted");
  refuse("<a>1234</a>", ErrorCode::POTENTIAL_OVERFLOW, options);
  refuse("<a x='1234'/>", ErrorCode::POTENTIAL_OVERFLOW, options);
  refuse("<a><![CDATA[1234]]></a>", ErrorCode::POTENTIAL_OVERFLOW, options);
  options = MappingOptions();
  options.max_payload = 10;
  options.buffer_size = 4;
  refuse("<a>12345678</a>", ErrorCode::PAYLOAD_TOO_LARGE, options);
  // Small buffer: names, references and UTF-8 sequences across buffer boundaries
  options = MappingOptions();
  options.buffer_size = 1;
  const std::string xml = "<?xml version=\"1.0\"?><élément attribut=\"&#x1F600;é\">&amp;\xF0\x9F\x98\x80</élément>";
  anch::ut::assertThat(events(xml, options) == events(xml), "Small buffer: {}", events(xml, options));
}

void
testPosition() {
  std::optional<MappingError> err = error("<a>\n  <b>\n</a>");
  anch::ut::assertThat(err && err->getLine() == 3 && std::string(err->what()).starts_with("line 3, column "),
		       "Error position: {}", err ? err->what() : "none");
  err = error("<a>\n\n   &x;</a>");
  anch::ut::assertThat(err && err->getLine() == 3 && err->getColumn() >= 4, "Error position: {}", err ? err->what() : "none");
}

void
testComments() {
  const std::string xml = "<?xml version=\"1.0\"?><!--c--><?p d?><a>x<!-- y -->z<?q?><b><!--e--></b></a><!--f-->";
  expect(xml, "<a>\"xz\"<b></b></a>");
  MappingOptions options;
  options.read_comments = true;
  expect(xml, "<!--c--><?p d?><a>\"x\"<!-- y -->\"z\"<?q?><b><!--e--></b></a><!--f-->", options);
  expect("<a>x<!--1--><!--2-->y</a>", "<a>\"x\"<!--1--><!--2-->\"y\"</a>", options);
  options.buffer_size = 1;
  expect(xml, "<!--c--><?p d?><a>\"x\"<!-- y -->\"z\"<?q?><b><!--e--></b></a><!--f-->", options);
  // Depth of comments and processing instructions
  std::istringstream input("<!--c--><a><!--d--></a>");
  options = MappingOptions();
  options.read_comments = true;
  ReaderContext reader(input, options);
  anch::ut::assertTrue(reader.next() == EventType::COMMENT && reader.depth() == 0, "Prolog comment depth");
  anch::ut::assertTrue(reader.next() == EventType::START_ELEMENT, "Root start");
  anch::ut::assertTrue(reader.next() == EventType::COMMENT && reader.depth() == 1 && reader.text() == "d"
		       && reader.attributes().empty(), "Comment in root");
  // Comments contents are limited when they are read
  options.max_text_size = 3;
  refuse("<a><!--1234--></a>", ErrorCode::POTENTIAL_OVERFLOW, options);
  options.read_comments = false;
  expect("<a><!--1234--></a>", "<a></a>", options);
}

void
testDeclarations() {
  std::istringstream input("<a xmlns=\"urn:a\" xmlns:p=\"urn:p\" b=\"1\"><p:c xmlns:p=\"urn:q\" xmlns=\"\"/></a>");
  ReaderContext reader(input);
  reader.next();
  anch::ut::assertTrue(reader.namespaces().size() == 2 && reader.namespaces()[0].prefix.empty()
		       && reader.namespaces()[0].uri == "urn:a" && reader.namespaces()[1].prefix == "p"
		       && reader.namespaces()[1].uri == "urn:p", "Root declarations");
  anch::ut::assertTrue(reader.lookupNamespace("p") == "urn:p" && reader.lookupNamespace("") == "urn:a"
		       && reader.lookupNamespace("xml") == "http://www.w3.org/XML/1998/namespace"
		       && !reader.lookupNamespace("q"), "Root scope");
  reader.next();
  anch::ut::assertTrue(reader.namespaces().size() == 2 && reader.lookupNamespace("p") == "urn:q"
		       && reader.lookupNamespace("") == "", "Child scope");
  reader.next();
  anch::ut::assertTrue(reader.namespaces().empty() && reader.lookupNamespace("p") == "urn:p", "Scope after the end");
}

void
testAccessors() {
  std::istringstream input("<p:a xmlns:p=\"urn:p\" p:x=\"1\" y=\"2\"><b>  </b><c><d/></c>end</p:a>");
  ReaderContext reader(input);
  anch::ut::assertTrue(reader.next() == EventType::START_ELEMENT && reader.depth() == 1, "Root start");
  anch::ut::assertTrue(reader.attribute("x", "urn:p") == "1" && reader.attribute("y") == "2" && !reader.attribute("x")
		       && reader.attributes().size() == 2, "Attributes (namespace declarations excluded)");
  anch::ut::assertTrue(reader.next() == EventType::START_ELEMENT && reader.name().local == "b" && reader.depth() == 2, "b start");
  anch::ut::assertTrue(reader.next() == EventType::TEXT && reader.whitespace() && reader.depth() == 2, "White spaces");
  anch::ut::assertTrue(reader.next() == EventType::END_ELEMENT && reader.name().local == "b" && reader.depth() == 2, "b end");
  anch::ut::assertTrue(reader.next() == EventType::START_ELEMENT && reader.name().local == "c", "c start");
  reader.skip();
  anch::ut::assertTrue(reader.event() == EventType::END_ELEMENT && reader.name().local == "c", "c skipped");
  anch::ut::assertTrue(reader.next() == EventType::TEXT && reader.text() == "end" && !reader.whitespace(), "Text");
  anch::ut::assertTrue(reader.next() == EventType::END_ELEMENT && reader.name().uri == "urn:p" && reader.depth() == 1, "Root end");
  anch::ut::assertTrue(reader.next() == EventType::END_DOCUMENT && reader.next() == EventType::END_DOCUMENT, "End of document");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH XML reader context unit tests")
    .description("Test AnCH XML reader context: well-formedness, namespaces, limits")
    .add("elements", testElements)
    .add("prolog", testProlog)
    .add("text", testText)
    .add("attributes", testAttributes)
    .add("namespaces", testNamespaces)
    .add("limits", testLimits)
    .add("position", testPosition)
    .add("accessors", testAccessors)
    .add("comments", testComments)
    .add("declarations", testDeclarations)
    ;
}

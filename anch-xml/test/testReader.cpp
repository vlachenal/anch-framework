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
#include "xml/reader.hpp"

#include <optional>
#include <sstream>
#include <string>

#include "events/observer.hpp"
#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::xml::ErrorCode;
using anch::xml::EventType;
using anch::xml::MappingError;
using anch::xml::MappingOptions;
using anch::xml::Reader;
using anch::xml::XMLItem;

namespace {

  /*!
   * Events of a document as text (see testReaderContext.cpp), depth after each event
   */
  class ItemsObserver: public anch::events::Observer<XMLItem> {
  public:
    std::string res;

    void
    handle(const anch::events::Event<XMLItem>& event) noexcept override {
      const XMLItem& item = event.body;
      switch(item.getType()) {
      case EventType::START_ELEMENT:
	res += '<';
	if(!item.getName().uri.empty()) {
	  res += '{' + std::string(item.getName().uri) + '}';
	}
	res += item.getName().local;
	for(const anch::xml::Attribute& attribute : item.getAttributes()) {
	  res += ' ' + std::string(attribute.name.local) + '=' + std::string(attribute.value);
	}
	res += '>';
	break;
      case EventType::END_ELEMENT:
	res += "</" + std::string(item.getName().local) + '>';
	break;
      case EventType::TEXT:
	res += '"' + std::string(item.getText()) + '"';
	break;
      case EventType::COMMENT:
	res += "<!--" + std::string(item.getText()) + "-->";
	break;
      case EventType::PROCESSING_INSTRUCTION:
	res += "<?" + std::string(item.getName().local) + ' ' + std::string(item.getText()) + "?>";
	break;
      case EventType::END_DOCUMENT:
	res += '$';
	break;
      }
      res += std::to_string(item.getDepth());
    }
  };

  /*!
   * Errors
   */
  class ErrorsObserver: public anch::events::Observer<MappingError> {
  public:
    std::optional<MappingError> error;
    int count = 0;

    void
    handle(const anch::events::Event<MappingError>& event) noexcept override {
      error = event.body;
      ++count;
    }
  };

  /*!
   * Bytes read
   */
  class SizeObserver: public anch::events::Observer<std::streamsize> {
  public:
    std::streamsize total = 0;
    int count = 0;

    void
    handle(const anch::events::Event<std::streamsize>& event) noexcept override {
      total += event.body;
      ++count;
    }
  };

}

void
testEvents() {
  std::istringstream input("<?xml version=\"1.0\"?><!--c--><a xmlns=\"urn:a\" id=\"1\">x<?p d?><b/></a>");
  MappingOptions options;
  options.read_comments = true;
  Reader reader(input, options);
  ItemsObserver items;
  ErrorsObserver errors;
  reader.itemObs().addObserver(items);
  reader.errorObs().addObserver(errors);
  reader.parse();
  anch::ut::assertThat(errors.count == 0, "Unexpected error: {}", errors.error ? errors.error->what() : "");
  const std::string expected = "<!--c-->0<{urn:a}a id=1>1\"x\"1<?p d?>1<{urn:a}b>2</b>2</a>1$0";
  anch::ut::assertThat(items.res == expected, "'{}' expected, '{}' found", expected, items.res);
}

void
testError() {
  std::istringstream input("<a>\n<b></a>");
  Reader reader(input);
  ItemsObserver items;
  ErrorsObserver errors;
  reader.itemObs().addObserver(items);
  reader.errorObs().addObserver(errors);
  reader.parse();
  anch::ut::assertThat(errors.count == 1 && errors.error->getErrorCode() == ErrorCode::INVALID_FORMAT
		       && errors.error->getLine() == 2, "Error expected at line 2: {}",
		       errors.error ? errors.error->what() : "none");
  anch::ut::assertThat(items.res == "<a>1\"\n\"1<b>2", "Events before the error: '{}'", items.res);
}

void
testSize() {
  const std::string xml = "<a><b>0123456789</b><c>0123456789</c></a>";
  std::istringstream input(xml);
  MappingOptions options;
  options.buffer_size = 8;
  Reader reader(input, options);
  SizeObserver size;
  ErrorsObserver errors;
  reader.sizeObs().addObserver(size);
  reader.errorObs().addObserver(errors);
  reader.parse();
  anch::ut::assertThat(errors.count == 0 && size.total == static_cast<std::streamsize>(xml.size()) && size.count > 1,
		       "{} bytes read in {} notifications", size.total, size.count);
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH XML SAX reader unit tests")
    .description("Test AnCH XML SAX reader: events, errors and read bytes notifications")
    .add("events", testEvents)
    .add("error", testError)
    .add("size", testSize)
    ;
}

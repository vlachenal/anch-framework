/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2026 Vincent Lachenal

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
/*
 * SAX reader: notifications of the events, of the errors and of the bytes read
 */
#include "yaml/reader.hpp"

#include <istream>
#include <sstream>
#include <stdexcept>
#include <streambuf>
#include <string>
#include <string_view>
#include <vector>

#include "events/observer.hpp"
#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::yaml::ErrorCode;
using anch::yaml::EventType;
using anch::yaml::MappingError;
using anch::yaml::MappingOptions;
using anch::yaml::Reader;
using anch::yaml::YAMLItem;

namespace {

  /*! Text of the events, with their depth */
  class ItemsObserver: public anch::events::Observer<YAMLItem> {
  public:
    std::string res;

    void
    handle(const anch::events::Event<YAMLItem>& event) noexcept override {
      const YAMLItem& item = event.body;
      switch(item.getType()) {
      case EventType::VNULL:
	res += "null";
	break;
      case EventType::TRUE:
	res += "true";
	break;
      case EventType::FALSE:
	res += "false";
	break;
      case EventType::FIELD:
	res += "field ";
	break;
      case EventType::NUMBER:
	res += "number ";
	break;
      case EventType::STRING:
	res += "string ";
	break;
      case EventType::BEGIN_OBJECT:
	res += '{';
	break;
      case EventType::END_OBJECT:
	res += '}';
	break;
      case EventType::BEGIN_ARRAY:
	res += '[';
	break;
      case EventType::END_ARRAY:
	res += ']';
	break;
      case EventType::END_DOCUMENT:
	res += "end";
	break;
      case EventType::END_STREAM:
	res += '$';
	break;
      }
      res.append(item.getText()).append("/").append(std::to_string(item.getDepth())).append(" ");
    }
  };

  /*! Errors */
  class ErrorsObserver: public anch::events::Observer<MappingError> {
  public:
    std::vector<MappingError> errors;

    void
    handle(const anch::events::Event<MappingError>& event) noexcept override {
      errors.push_back(event.body);
    }
  };

  /*! Bytes read */
  class SizeObserver: public anch::events::Observer<std::streamsize> {
  public:
    std::vector<std::streamsize> sizes;

    void
    handle(const anch::events::Event<std::streamsize>& event) noexcept override {
      sizes.push_back(event.body);
    }
  };

  /*! Notifications of a reader */
  struct Notifications {
    ItemsObserver items;
    ErrorsObserver errors;
    SizeObserver sizes;

    explicit Notifications(Reader& reader) {
      reader.itemObs().addObserver(items);
      reader.errorObs().addObserver(errors);
      reader.sizeObs().addObserver(sizes);
      reader.parse();
    }
  };

  /*! Stream buffer which can not be read */
  class LostBuffer: public std::streambuf {
  protected:
    int_type underflow() override { throw std::runtime_error("connection lost"); }
  };

  constexpr std::string_view SAMPLE = "a: [1, x, ~]\nb: {c: true}\n---\nfalse\n";

  constexpr std::string_view SAMPLE_ITEMS = "{/1 field a/1 [/2 number 1/2 string x/2 null/2 ]/2 "
    "field b/1 {/2 field c/2 true/2 }/2 }/1 end/0 false/0 end/0 $/0 ";

}

void
testEvents() {
  Reader text(SAMPLE);
  const Notifications fromText(text);
  anch::ut::assertThat(fromText.errors.errors.empty(), "Unexpected error with a text");
  anch::ut::assertThat(fromText.items.res == SAMPLE_ITEMS, "Text: '{}'", fromText.items.res);
  anch::ut::assertThat(fromText.sizes.sizes.empty(), "A text is not read");
  std::istringstream input{std::string(SAMPLE)};
  Reader stream(input);
  const Notifications fromStream(stream);
  anch::ut::assertThat(fromStream.errors.errors.empty(), "Unexpected error with a stream");
  anch::ut::assertThat(fromStream.items.res == SAMPLE_ITEMS, "Stream: '{}'", fromStream.items.res);
  std::istringstream empty;
  Reader nothing(empty);
  const Notifications fromNothing(nothing);
  anch::ut::assertThat(fromNothing.items.res == "$/0 " && fromNothing.errors.errors.empty(), "Empty stream: '{}'",
		       fromNothing.items.res);
}

void
testErrors() {
  std::istringstream input("a: 1\nb: ]\n");
  Reader reader(input);
  Notifications found(reader);
  anch::ut::assertThat(found.items.res == "{/1 field a/1 number 1/1 field b/1 ", "Events before the error: '{}'",
		       found.items.res);
  anch::ut::assertThat(found.errors.errors.size() == 1, "{} errors", found.errors.errors.size());
  const MappingError& error = found.errors.errors.front();
  anch::ut::assertThat(error.getErrorCode() == ErrorCode::INVALID_FORMAT && error.getLine() == 2
		       && error.getColumn() == 4, "Error: {}", error.what());
  // The reader can not continue after an error
  reader.parse();
  anch::ut::assertThat(found.errors.errors.size() == 2, "The error is notified again");
  anch::ut::assertThat(found.items.res == "{/1 field a/1 number 1/1 field b/1 ", "No event after the error");
  // Limits
  MappingOptions options;
  options.max_payload = 4;
  Reader limited("a: 1\nb: 2\n", options);
  const Notifications refused(limited);
  anch::ut::assertThat(refused.errors.errors.size() == 1, "{} errors", refused.errors.errors.size());
  anch::ut::assertThat(refused.errors.errors.front().getErrorCode() == ErrorCode::PAYLOAD_TOO_LARGE, "Payload limit");
  anch::ut::assertThat(refused.items.res.empty(), "No event of a payload which is too large");
  // Error which does not come from the document
  LostBuffer buffer;
  std::istream lost(&buffer);
  Reader lostReader(lost);
  const Notifications failed(lostReader);
  anch::ut::assertThat(failed.items.res.empty() && failed.errors.errors.size() == 1
		       && failed.errors.errors.front().getErrorCode() == ErrorCode::UNKNOWN, "Stream error");
}

void
testSizes() {
  const std::string yaml = "a: 0123456789\nb: 0123456789\n";
  std::istringstream input(yaml);
  MappingOptions options;
  options.buffer_size = 8;
  Reader reader(input, options);
  const Notifications found(reader);
  std::streamsize total = 0;
  for(const std::streamsize size : found.sizes.sizes) {
    anch::ut::assertThat(size > 0, "Read of {} bytes", size);
    total += size;
  }
  anch::ut::assertThat(found.errors.errors.empty() && total == static_cast<std::streamsize>(yaml.size()),
		       "{} bytes read", total);
  anch::ut::assertThat(found.sizes.sizes.size() > 1 && found.sizes.sizes.front() == 8, "{} reads",
		       found.sizes.sizes.size());
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH YAML SAX reader")
    .description("Test the notifications of the SAX reader")
    .add("events", testEvents)
    .add("errors", testErrors)
    .add("sizes", testSizes);
}

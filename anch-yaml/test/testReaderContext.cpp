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
 * Reader: events, positions, streams, errors and limits
 */
#include <algorithm>
#include <functional>
#include <sstream>
#include <stdexcept>
#include <streambuf>

#include "ut/unit.hpp"
#include "values.hpp"

using anch::yaml::ErrorCode;
using anch::yaml::EventType;
using anch::yaml::MappingError;
using anch::yaml::MappingOptions;
using anch::yaml::ReaderContext;
using anch::yaml::test::error;
using anch::yaml::test::events;
using anch::yaml::test::expect;
using anch::yaml::test::refuse;

namespace {

  /*! Every kind of node, line break and position */
  constexpr std::string_view SAMPLE = "\uFEFF\u00e9: [1,\r\n  \"\u00e9\" , x]\r\n# c\rb: &a\n  - {c: ~}\nd: *a\n"
    "...\n--- !!str\n";

  /*! Its events */
  constexpr std::string_view SAMPLE_EVENTS =
    "{/1@1:1 \u00e9:/1@1:1 [/2@1:4 1/2@1:5 \"\u00e9\"/2@2:3 \"x\"/2@2:9 ]/2@2:10 "
    "b:/1@4:1 [/2@5:3 {/3@5:5 c:/3@5:6 null/3@5:9 }/3@5:10 ]/2@6:1 "
    "d:/1@6:1 [/2@6:4 {/3@6:4 c:/3@6:4 null/3@6:4 }/3@6:4 ]/2@6:4 }/1@7:1 ;/0@7:1 "
    "\"\"/0@8:5 ;/0@9:1";

  /*! Stream buffer which gives the text by small parts, and may fail at the end */
  class SlowBuffer: public std::streambuf {
  private:
    std::string _text;
    std::size_t _size;
    std::size_t _offset = 0;
    bool _fail;
  public:
    SlowBuffer(std::string_view text, std::size_t size, bool fail = false): _text(text), _size(size), _fail(fail) {}
  protected:
    int_type underflow() override {
      if(_offset == _text.size()) {
	if(_fail) {
	  throw std::runtime_error("connection lost");
	}
	return traits_type::eof();
      }
      char* const begin = _text.data() + _offset;
      const std::size_t count = std::min(_size, _text.size() - _offset);
      _offset += count;
      setg(begin, begin, begin + count);
      return traits_type::to_int_type(*begin);
    }
  };

  /*! Stream buffer which has characters, but does not give them */
  class StuckBuffer: public std::stringbuf {
  public:
    using std::stringbuf::stringbuf;
  protected:
    std::streamsize xsgetn(char*, std::streamsize) override { return 0; }
  };

  /*! Repeat a text, whose '#' is replaced by the index, until a size is reached */
  std::string
  repeat(std::string_view text, std::size_t size = 256 * 1024) {
    std::string res;
    const std::size_t number = text.find('#');
    for(std::size_t i = 0 ; res.size() < size ; ++i) {
      res += text.substr(0, number);
      if(number != std::string_view::npos) {
	res.append(std::to_string(i)).append(text.substr(number + 1));
      }
    }
    return res;
  }

}

void
testEvents() {
  ReaderContext sample(SAMPLE);
  const std::string found = events(sample);
  anch::ut::assertThat(found == SAMPLE_EVENTS, "Events: '{}' expected, '{}' found", SAMPLE_EVENTS, found);
  // Accessors
  MappingOptions options;
  options.max_depth = 12;
  ReaderContext reader("a: 1", options);
  anch::ut::assertThat(reader.options().max_depth == 12, "Options");
  anch::ut::assertThat(reader.event() == EventType::END_DOCUMENT && reader.text().empty() && reader.depth() == 0
		       && reader.line() == 1 && reader.column() == 1, "Before the first event");
  anch::ut::assertThat(reader.next() == EventType::BEGIN_OBJECT && reader.event() == EventType::BEGIN_OBJECT
		       && reader.text().empty(), "Object");
  anch::ut::assertThat(reader.next() == EventType::FIELD && reader.text() == "a", "Field");
  anch::ut::assertThat(reader.next() == EventType::NUMBER && reader.text() == "1", "Number");
  anch::ut::assertThat(reader.next() == EventType::END_OBJECT && reader.text().empty(), "End of the object");
  anch::ut::assertThat(reader.next() == EventType::END_DOCUMENT, "End of the document");
  anch::ut::assertThat(reader.next() == EventType::END_STREAM && reader.next() == EventType::END_STREAM,
		       "End of the text");
  // View without text
  ReaderContext none{std::string_view()};
  anch::ut::assertThat(none.next() == EventType::END_STREAM, "Nothing to read");
}

void
testSkip() {
  ReaderContext reader("a: {b: [1, {c: 2}], d: 3}\ne: [[1], 2]\nf: &x [1, [2]]\ng: *x\nh: 1\n");
  const auto field = [&reader](std::string_view name) {
    anch::ut::assertThat(reader.next() == EventType::FIELD && reader.text() == name && reader.depth() == 1,
			 "Field {} expected", name);
  };
  const auto skipped = [&reader](EventType event, std::size_t depth) {
    reader.skip();
    anch::ut::assertThat(reader.event() == event && reader.depth() == depth, "Value has not been skipped");
  };
  reader.next();
  field("a");
  skipped(EventType::END_OBJECT, 2);
  field("e");
  reader.next();
  skipped(EventType::END_ARRAY, 2);
  field("f");
  skipped(EventType::END_ARRAY, 2);
  field("g");
  reader.next(); // alias
  skipped(EventType::END_ARRAY, 2);
  field("h");
  skipped(EventType::NUMBER, 1);
  skipped(EventType::NUMBER, 1); // nothing to skip
  reader.next();
  skipped(EventType::END_OBJECT, 1);
  ReaderContext root("[[], {a: []}] # comment");
  root.next();
  root.skip();
  anch::ut::assertThat(root.event() == EventType::END_ARRAY && root.depth() == 1 && root.column() == 13, "Root array");
  anch::ut::assertThat(root.next() == EventType::END_DOCUMENT, "Document after the root array");
}

void
testStreams() {
  for(const std::size_t size : {1U, 2U, 3U, 7U, 20U, 64U, 65536U}) {
    MappingOptions options;
    options.buffer_size = size;
    std::istringstream input{std::string(SAMPLE)};
    ReaderContext reader(input, options);
    anch::ut::assertThat(input.tellg() == 0, "The stream is read by the first call of next()");
    anch::ut::assertThat(events(reader) == SAMPLE_EVENTS, "Stream, buffer size {}", size);
    for(const std::size_t part : {1U, 5U, 1000U}) {
      SlowBuffer buffer(SAMPLE, part);
      std::istream slow(&buffer);
      ReaderContext slowReader(slow, options);
      anch::ut::assertThat(events(slowReader) == SAMPLE_EVENTS, "Slow stream, buffer size {}, parts of {}", size, part);
    }
  }
  std::istringstream empty;
  ReaderContext none(empty);
  anch::ut::assertThat(none.next() == EventType::END_STREAM, "Empty stream");
  MappingOptions options;
  options.buffer_size = 0;
  std::istringstream input("a");
  ReaderContext reader(input, options);
  anch::ut::assertThat(reader.next() == EventType::STRING && reader.text() == "a", "Buffer size 0");
  // Errors of the stream
  StuckBuffer stuck("a: 1\n");
  std::istream stuckStream(&stuck);
  ReaderContext stuckReader(stuckStream);
  anch::ut::assertThat(stuckReader.next() == EventType::END_STREAM, "Stream which gives nothing");
  SlowBuffer buffer("a: 1\n", 3, true);
  std::istream lost(&buffer);
  ReaderContext lostReader(lost);
  for(int i = 0 ; i < 2 ; ++i) {
    try {
      lostReader.next();
      anch::ut::assertTrue(false, "The error of the stream has been lost");
    } catch(const std::runtime_error& err) {
      anch::ut::assertThat(std::string_view(err.what()) == "connection lost", "Unexpected error: {}", err.what());
    }
  }
}

void
testErrors() {
  // The same error is raised again
  ReaderContext reader("- a\n- 'b' c\n- d\n");
  anch::ut::assertThat(reader.next() == EventType::BEGIN_ARRAY && reader.next() == EventType::STRING, "First events");
  for(int i = 0 ; i < 3 ; ++i) {
    try {
      reader.next();
      anch::ut::assertTrue(false, "Invalid text has been read");
    } catch(const MappingError& err) {
      anch::ut::assertThat(std::string_view(err.what()) == "line 2, column 7: unexpected content after a quoted scalar"
			   && err.getErrorCode() == ErrorCode::INVALID_FORMAT && err.getLine() == 2
			   && err.getColumn() == 7, "Unexpected error: {}", err.what());
    }
  }
  anch::ut::assertThat(reader.event() == EventType::STRING && reader.text() == "a", "Last event before the error");
  // Error of the application
  ReaderContext values("a: 1\n\u00e9: x\n");
  while(values.next() != EventType::STRING) {}
  try {
    values.fail(ErrorCode::CONSTRAINT_VIOLATION, "number expected");
  } catch(const MappingError& err) {
    anch::ut::assertThat(std::string_view(err.what()) == "line 2, column 4: number expected"
			 && err.getErrorCode() == ErrorCode::CONSTRAINT_VIOLATION, "Unexpected error: {}", err.what());
  }
  // Texts of the document in the messages
  const auto duplicated = [](const std::string& name, const std::string& expected) {
    const std::optional<MappingError> err = error("? " + name + "\n? " + name + "\n");
    const std::string message = "line 2, column 3: field " + expected + " is duplicated";
    anch::ut::assertThat(err && err->what() == message, "'{}' expected, '{}' found", message, err ? err->what() : "");
  };
  duplicated("a", "'a'");
  duplicated("''", "''");
  duplicated(std::string(64, 'a'), "'" + std::string(64, 'a') + "'");
  duplicated(std::string(1000, 'a'), "'" + std::string(64, 'a') + "...'");
  duplicated(std::string(63, 'a') + "\u00e9\u00e9", "'" + std::string(63, 'a') + "...'"); // characters are not cut
  duplicated(R"("\e[31m\x7f\u0085\u009f\u00a0\n")", "'\\x1b[31m\\x7f\\x85\\x9f\u00a0\\x0a'");
}

void
testCharacters() {
  for(std::size_t size = 0 ; size < 200 ; ++size) {
    const std::string column = "1:" + std::to_string(size + 1);
    for(std::string_view invalid : {"\x01", "\x1f", "\xff", "\x80", "\xc3", "\xc3(", "\xc0\x80", "\xe0\x80\x80",
				    "\xe2\x82", "\xed\xa0\x80", "\xf0\x80\x80\x80", "\xf4\x90\x80\x80",
				    "\xf5\x80\x80\x80"}) {
      refuse(std::string(size, 'a') + std::string(invalid) + std::string(100, 'a'), column);
      refuse(std::string(size, 'a') + std::string(invalid), column);
    }
    const std::string valid = std::string(size, 'a') + "\u0080\u07ff\u0800\ud7ff\ue000\uffff\U00010000\U0010ffff";
    expect(valid, '"' + valid + '"');
  }
  refuse(std::string_view("a\0", 2), "1:2");
  const std::optional<MappingError> control = error("a: \x07");
  anch::ut::assertThat(control && std::string_view(control->what()) == "line 1, column 4: invalid character U+0007",
		       "Unexpected message: {}", control ? control->what() : "none");
}

void
testLimits() {
  const MappingOptions defaults;
  anch::ut::assertThat(defaults.max_payload == 0 && defaults.max_depth == 512
		       && defaults.max_alias_expansion == 16777216 && defaults.accept_version_1_1, "Default options");
  // Payload
  const std::string yaml = "a: 1\nb: 2\n";
  MappingOptions options;
  options.max_payload = yaml.size();
  expect(yaml, R"({"a":1,"b":2})", options);
  options.max_payload = 7;
  refuse(yaml, "2:3", ErrorCode::PAYLOAD_TOO_LARGE, options);
  refuse("a: 123\r\nb: 2\r\n", "1:8", ErrorCode::PAYLOAD_TOO_LARGE, options); // between CR and LF
  std::istringstream large(repeat("- a\n"));
  ReaderContext largeReader(large, options);
  try {
    largeReader.next();
    anch::ut::assertTrue(false, "The text is too large");
  } catch(const MappingError& err) {
    anch::ut::assertThat(err.getErrorCode() == ErrorCode::PAYLOAD_TOO_LARGE && large.tellg() == 8,
			 "The stream should not be read after the limit: {}", err.what());
  }
  // Depth
  options = MappingOptions();
  options.max_depth = 3;
  expect("[[[]], {a: [], b: {}}]", R"([[[]],{"a":[],"b":{}}])", options);
  refuse("[[[[]]]]", "1:4", ErrorCode::POTENTIAL_OVERFLOW, options);
  refuse("- - - - a", "1:7", ErrorCode::POTENTIAL_OVERFLOW, options);
  refuse("a:\n  b:\n    c:\n      d: 1", "4:7", ErrorCode::POTENTIAL_OVERFLOW, options);
  refuse("[[[a: b]]]", "1:4", ErrorCode::POTENTIAL_OVERFLOW, options);
  expect("- &a [[]]\n- *a\n", "[[[]],[[]]]", options);
  refuse("- &a [[]]\n- [*a]\n", "2:4", ErrorCode::POTENTIAL_OVERFLOW, options);
  options = MappingOptions();
  expect(std::string(512, '[') + std::string(512, ']'), std::string(512, '[') + std::string(512, ']'));
  refuse(std::string(513, '['), "1:513", ErrorCode::POTENTIAL_OVERFLOW);
  options.max_depth = 0;
  for(std::string_view text : {"[", "{a: ", "- ", "? ", "[a: "}) {
    std::string deep;
    for(std::size_t i = 0 ; i < 100000 ; ++i) {
      deep += text;
    }
    ReaderContext deepReader(deep, options);
    std::size_t depth = 0;
    try {
      while(deepReader.next() != EventType::END_STREAM) {
	depth = std::max(depth, deepReader.depth());
      }
    } catch(const MappingError& err) {
      anch::ut::assertThat(!text.contains('-'), "Unexpected error: {}", err.what()); // unclosed collection, or key
    }
    anch::ut::assertThat(depth >= 100000 || text.contains('?'), "Depth of '{}...': {}", text, depth);
  }
  // Aliases: 1 + size of the text for each event
  options = MappingOptions();
  options.max_alias_expansion = 12;
  expect("- &a abc\n- [*a, *a, *a]\n", R"(["abc",["abc","abc","abc"]])", options);
  refuse("- &a abc\n- [*a, *a, *a, *a]\n", "2:16", ErrorCode::POTENTIAL_OVERFLOW, options);
  expect("- &a [1, abc]\n- *a\n", R"([[1,"abc"],[1,"abc"]])", options);
  const std::string documents = "- &a [1, abc]\n- *a\n---\n- &a b\n- *a\n- *a\n"; // 8 + 2 + 2
  expect(documents, "[[1,\"abc\"],[1,\"abc\"]]\n[\"b\",\"b\",\"b\"]", options);
  refuse(documents + "- *a\n", "7:3", ErrorCode::POTENTIAL_OVERFLOW, options);
  std::string laughs = "- &a0 lol\n";
  for(int i = 1 ; i < 10 ; ++i) {
    laughs += std::format("- &a{0} [*a{1}, *a{1}, *a{1}, *a{1}, *a{1}, *a{1}, *a{1}, *a{1}, *a{1}]\n", i, i - 1);
  }
  options.max_alias_expansion = 100000;
  const auto strings = [&options](std::string_view text) {
    ReaderContext reader(text, options);
    std::size_t count = 0;
    while(reader.next() != EventType::END_STREAM) {
      count += (reader.event() == EventType::STRING) ? 1U : 0U;
    }
    return count;
  };
  try {
    strings(laughs);
    anch::ut::assertTrue(false, "The aliases should be limited");
  } catch(const MappingError& err) {
    anch::ut::assertThat(err.getErrorCode() == ErrorCode::POTENTIAL_OVERFLOW
			 && std::string_view(err.what()).ends_with("aliases give more than 100000 events and characters"),
			 "Unexpected error: {}", err.what());
  }
  options.max_alias_expansion = 0;
  const std::size_t count = strings(std::string_view(laughs).substr(0, laughs.find("- &a7")));
  anch::ut::assertThat(count == 597871, "{} strings", count); // 9^0 + ... + 9^6
}

void
testHostile() {
  // The time must be proportional to the size: the test has a timeout, which a quadratic time exceeds (at least with
  // the sanitizers, which are slow)
  const std::string many(256 * 1024, 'x');
  const std::string deep = std::string(400, '[') + std::string(400, ']');
  const std::vector<std::string> valid = {
    // Separations
    repeat("# comment\n"), repeat("\n") + "a", repeat(" \t\n"), "a:" + repeat(" ") + "b", "[" + repeat("\n") + "]",
    "[a" + repeat(" ") + ",b]", "a: b\n" + repeat("\n") + "c: d",
    // Plain scalars
    "a: b\n" + repeat("  c\n"), "a: b\n" + repeat("  \n") + "  c", "a: " + repeat("b:c#d"), "a: " + repeat("b "),
    // Quoted scalars
    "a: '" + repeat("''") + "'", "a: \"" + repeat("\\n") + "\"", "a: \"" + repeat("  b\n") + "  \"",
    "a: \"" + repeat("\n") + "  \"",
    // Block scalars
    "|\n" + repeat(" \n"), "|\n" + repeat(" a\n"), ">\n" + repeat(" a\n\n"), "- |+\n" + repeat("\n") + "- b",
    // Collections
    repeat("- a\n"), repeat("-\n"), repeat("- a: b\n"), repeat("k#: v\n"), repeat("? k#\n"),
    "[" + repeat("a,") + "]", "[" + repeat("[],") + "]", "[" + repeat("a: b,") + "]", "[" + repeat(deep + ",") + "]",
    "{" + repeat("k#,") + "}", "- {" + repeat(std::string(1000, 'k') + "#: v,") + "}",
    // Anchors
    repeat("- &a# b\n"), repeat("- &a b\n"), "- &a b\n" + repeat("- *a\n"), "- &a []\n" + repeat("- [*a]\n"),
    "&a [" + repeat("1,") + "]", "- &a0 []\n" + repeat("- &a#\n  - 1\n"), repeat("- &a [&b [&c [1]]]\n"),
    // Documents, directives
    repeat("---\n"), repeat("--- a\n"), repeat("...\n"), repeat("a\n...\n"), repeat("%NAME\n") + "---",
    repeat("%TAG !a#! b\n") + "---",
    // Tags
    repeat("- !!str a\n"), repeat("- !<tag:yaml.org,2002:str> a\n"), "- !" + many + " a",
    "%TAG !a! tag:" + many + "\n---\n" + repeat("- !a!b c\n"),
    // Numbers
    "- 0x" + repeat("f"), "- 0o" + repeat("7"), "- 1" + repeat("0") + ".5", "{? 0." + repeat("0") + "1 : a}",
    "{? 1" + repeat("0") + ".0 : a}"
  };
  for(const std::string& yaml : valid) {
    std::size_t line = 0;
    try {
      ReaderContext reader(yaml);
      while(reader.next() != EventType::END_STREAM) {
	line = reader.line(); // positions are computed from the previous one
      }
    } catch(const MappingError& err) {
      anch::ut::assertThat(false, "'{}...', line {}: {}", yaml.substr(0, 40), line, err.what());
    }
  }
  const std::vector<std::string> invalid = {
    repeat("["), repeat("{a: "), repeat("- "), repeat("? "), "[" + repeat("a,"), "\"" + many, "'" + many,
    "'" + repeat("''"), many + ": a", "\"" + many + "\": a", "[" + many + ": a]", repeat("a: b\n"),
    repeat("k#: v\n") + "k0: v", repeat("%NAME\n"), "a: b\n" + repeat("\n") + "\t- c",
    "|\n" + repeat(" \n") + "  \n a", repeat("- &a# b\n") + "- *b"
  };
  for(const std::string& yaml : invalid) {
    anch::ut::assertThat(error(yaml).has_value(), "'{}...' should be refused", yaml.substr(0, 40));
  }
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH YAML reader")
    .description("Events, positions, streams, errors and limits")
    .add("events", testEvents)
    .add("skip", testSkip)
    .add("streams", testStreams)
    .add("errors", testErrors)
    .add("characters", testCharacters)
    .add("limits", testLimits)
    .add("hostile", testHostile);
}

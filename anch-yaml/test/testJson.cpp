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
 * Conversion to JSON: values, documents which JSON can not have, streams and errors
 */
#include "yaml/json.hpp"

#include <algorithm>
#include <functional>
#include <sstream>
#include <streambuf>
#include <string>
#include <string_view>

#include "json/lexer.hpp"
#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::yaml::ErrorCode;
using anch::yaml::MappingError;
using anch::yaml::MappingOptions;

namespace {

  /*! Check the JSON text of a document, given by each overload */
  void
  expect(std::string_view yaml, std::string_view expected, const MappingOptions& options = MappingOptions()) {
    const std::string text(yaml);
    try {
      const std::string json = anch::yaml::toJson(yaml, options);
      anch::ut::assertThat(json == expected, "'{}': '{}' expected, '{}' found", yaml, expected, json);
      std::istringstream input(text);
      anch::ut::assertThat(anch::yaml::toJson(input, options) == expected, "'{}': stream to string", yaml);
      std::ostringstream output;
      anch::yaml::toJson(yaml, output, options);
      anch::ut::assertThat(output.str() == expected && output.good(), "'{}': text to stream", yaml);
      std::istringstream again(text);
      std::ostringstream copy;
      anch::yaml::toJson(again, copy, options);
      anch::ut::assertThat(copy.str() == expected && copy.good(), "'{}': stream to stream", yaml);
      // anch-json reads it
      std::istringstream json2(json);
      anch::json::ReaderContext reader(json2, anch::json::MappingOptions());
      anch::json::lexUnknown(reader);
      anch::json::lexEnd(reader);
    } catch(const MappingError& error) {
      anch::ut::assertThat(false, "Unexpected error for '{}': {}", yaml, error.what());
    }
  }

  /*! Check the error of a document, raised by each overload */
  void
  refuse(std::string_view yaml, ErrorCode code, std::string_view position,
	 const MappingOptions& options = MappingOptions()) {
    const std::string text(yaml);
    std::istringstream input(text);
    std::istringstream again(text);
    std::ostringstream output;
    const std::function<void()> conversions[] = {
      [&]() { anch::yaml::toJson(yaml, options); },
      [&]() { anch::yaml::toJson(input, options); },
      [&]() { anch::yaml::toJson(yaml, output, options); },
      [&]() { anch::yaml::toJson(again, output, options); }
    };
    for(const std::function<void()>& conversion : conversions) {
      try {
	conversion();
      } catch(const MappingError& error) {
	const std::string found = std::to_string(error.getLine()) + ":" + std::to_string(error.getColumn());
	anch::ut::assertThat(error.getErrorCode() == code && found == position, "'{}': {}", yaml, error.what());
	continue;
      }
      anch::ut::assertThat(false, "'{}' should be refused", yaml);
    }
  }

  /*! Stream buffer which accepts a limited number of characters */
  class FullBuffer: public std::streambuf {
  private:
    std::streamsize _free;
  public:
    explicit FullBuffer(std::streamsize size): _free(size) {}
  protected:
    std::streamsize xsputn(const char*, std::streamsize size) override {
      const std::streamsize written = std::min(size, _free);
      _free -= written;
      return written;
    }
  };

}

void
testValues() {
  expect("~", "null");
  expect("yes", "\"yes\"");
  expect("TRUE", "true");
  expect("False", "false");
  expect("+0x1F", "\"+0x1F\"");
  expect("0x1F", "31");
  expect("12345678901234567890.50", "12345678901234567890.50");
  expect("[]", "[]");
  expect("{}", "{}");
  expect("- 1\n- [2, []]\n- {}\n- - 3\n  - a: 4\n    b: [5]\n    c:\n- x",
	 R"([1,[2,[]],{},[3,{"a":4,"b":[5],"c":null}],"x"])");
  expect("a:\n  b: {c: [~, {d: e}], f: {}}\n  g: 1\nh: 2", R"({"a":{"b":{"c":[null,{"d":"e"}],"f":{}},"g":1},"h":2})");
  // Names of the fields
  expect("{200: a, 1.50: b, true: c, ~: d, .inf: e, \"x\\\"y\": f}",
	 R"({"200":"a","1.5":"b","true":"c","":"d","Infinity":"e","x\"y":"f"})");
  // Escaped characters
  expect("\"\\0\\a\\t\\\"\\\\\\/\\x7F\\N\\u2028\\U0001F600é\"",
	 "\"\\u0000\\u0007\\t\\\"\\\\/\x7F\u0085\u2028\U0001F600é\"");
  expect("|\n  a\n   b\n", "\"a\\n b\\n\"");
  // Aliases
  expect("a: &x {b: [1, &y c]}\nd: *x\n*y : *y", R"({"a":{"b":[1,"c"]},"d":{"b":[1,"c"]},"c":"c"})");
  // JSON is YAML
  constexpr std::string_view JSON = R"({"a":[1,-2.5e+3,"b\n",true,false,null,{},[]],"":{"c":{"d":"\u001f"}}})";
  expect(JSON, JSON);
}

void
testDocuments() {
  for(const std::string_view empty : {"", "\n", "# comment\n", "\uFEFF", "...\n", "# a\n...\n# b\n"}) {
    expect(empty, "null");
  }
  expect("---", "null");
  expect("--- a\n...\n", "\"a\"");
  expect("%YAML 1.2\n---\na: 1\n...\n# end\n", R"({"a":1})");
  refuse("a: 1\n---\nb: 2\n", ErrorCode::UNSUPPORTED, "3:1");
  refuse("--- a\n--- b\n", ErrorCode::UNSUPPORTED, "2:5");
  refuse("---\n---\n", ErrorCode::UNSUPPORTED, "2:4");
  refuse("a\n---\n]", ErrorCode::INVALID_FORMAT, "3:1");
}

void
testNumbers() {
  expect("[1e400, 0.10, 007, 1_000, 0o17, -0]", R"([1e400,0.10,7,"1_000",15,-0])");
  refuse(".inf", ErrorCode::UNSUPPORTED, "1:1");
  refuse("a: 1\nb: [2, -.INF]", ErrorCode::UNSUPPORTED, "2:8");
  refuse("a:\n  - .nan\n", ErrorCode::UNSUPPORTED, "2:5");
  refuse("0x1" + std::string(300, '0'), ErrorCode::UNSUPPORTED, "1:1");
  expect("[\".inf\", !!str .nan]", R"([".inf",".nan"])");
  // The scalars are never given as they are written in the document
  expect("{007: 0x1F, True: +1, 1.50: ~}", R"({"7":31,"true":1,"1.5":null})", {.raw_scalars = true});
}

void
testStreams() {
  // JSON text which is larger than the buffers
  std::string yaml;
  std::string expected = "[";
  for(int i = 0 ; i < 5000 ; ++i) {
    yaml += "- name: Pet \"" + std::to_string(i) + "\"\n  id: " + std::to_string(i) + "\n";
    expected += (i == 0 ? "" : ",") + std::string("{\"name\":\"Pet \\\"") + std::to_string(i) + "\\\"\",\"id\":"
      + std::to_string(i) + "}";
  }
  expected += "]";
  expect(yaml, expected);
  expect("- |\n  " + std::string(100000, 'x') + "\n", "[\"" + std::string(100000, 'x') + "\\n\"]");
  // Output stream which fails
  for(const std::streamsize size : {0, 1000, 20000}) {
    FullBuffer buffer(size);
    std::ostream output(&buffer);
    anch::yaml::toJson(yaml, output);
    anch::ut::assertThat(output.bad(), "{} characters can be written: the stream should be in error", size);
  }
  std::ostringstream output;
  output << "json: ";
  anch::yaml::toJson("a: 1", output);
  output << " end";
  anch::ut::assertThat(output.str() == R"(json: {"a":1} end)", "'{}'", output.str());
}

void
testSizes() {
  // About 6 times the size of the text and of the aliased values, counted by max_alias_expansion, at most
  const auto check = [](const std::string& name, const std::string& yaml, std::size_t aliases, double ratio) {
    MappingOptions options;
    options.max_alias_expansion = std::max<std::size_t>(aliases, 1);
    const std::string json = anch::yaml::toJson(yaml, options);
    const double found = static_cast<double>(json.size()) / static_cast<double>(yaml.size() + aliases);
    anch::ut::assertThat(found > ratio && found <= 6., "{}: {} times larger", name, found);
    if(aliases != 0) {
      --options.max_alias_expansion;
      refuse(yaml, ErrorCode::POTENTIAL_OVERFLOW, "3:3", options);
    }
  };
  const auto repeat = [](std::string_view text, std::size_t count) {
    std::string res;
    for(std::size_t i = 0 ; i < count ; ++i) {
      res += text;
    }
    return res;
  };
  check("names", "[" + repeat("{1e20,2e20,3e20,4e20,5e20,6e20,7e20,8e20,9e20},", 1000) + "]", 0, 5.5);
  check("empty names", "[" + repeat(":,", 1000) + "]", 0, 4.9);
  check("control characters", "\"" + repeat("\\a", 1000) + "\"", 0, 2.9);
  // Each alias: 1000 characters and their event, then 1000 events and the two ones of the array
  check("aliased characters", "- &a \"" + repeat("\\a", 1000) + "\"\n- *a\n- *a\n", 2 * 1001, 4.4);
  check("aliased values", "- &a [" + repeat("false,", 1000) + "]\n- *a\n- *a\n", 2 * 1002, 2.2);
}

void
testErrors() {
  refuse("a: 1\nb: ]\n", ErrorCode::INVALID_FORMAT, "2:4");
  refuse("a: 1\n\"a\": 2\n", ErrorCode::DUPLICATED_FIELD, "2:1");
  refuse("a: *b", ErrorCode::INVALID_FORMAT, "1:4");
  refuse("{a: 1}: 2", ErrorCode::UNSUPPORTED, "1:1");
  // Limits
  MappingOptions options;
  options.max_payload = 4;
  expect("a: 1", R"({"a":1})", options);
  refuse("a: 12", ErrorCode::PAYLOAD_TOO_LARGE, "1:5", options);
  options = MappingOptions();
  options.max_depth = 2;
  expect("[[1]]", "[[1]]", options);
  refuse("[[[1]]]", ErrorCode::POTENTIAL_OVERFLOW, "1:3", options);
  options = MappingOptions();
  options.max_alias_expansion = 5;
  refuse("a: &a 1234\nb: *a\nc: *a", ErrorCode::POTENTIAL_OVERFLOW, "3:4", options);
  options = MappingOptions();
  options.accept_version_1_1 = false;
  refuse("%YAML 1.1\n--- yes", ErrorCode::UNSUPPORTED, "1:1", options);
  // The output stream has received the beginning of the JSON text
  std::ostringstream output;
  try {
    anch::yaml::toJson("a: 1\nb: ]", output);
    anch::ut::assertThat(false, "Error expected");
  } catch(const MappingError&) {
    anch::ut::assertThat(output.str() == R"({"a":1,"b":)", "'{}'", output.str());
  }
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH YAML conversion to JSON")
    .description("Test the conversion of YAML documents to JSON")
    .add("values", testValues)
    .add("documents", testDocuments)
    .add("numbers", testNumbers)
    .add("streams", testStreams)
    .add("sizes", testSizes)
    .add("errors", testErrors);
}

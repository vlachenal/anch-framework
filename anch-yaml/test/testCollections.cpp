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
 * Objects and arrays: block and flow styles, indentation, names of the fields
 */
#include "ut/unit.hpp"
#include "values.hpp"

using anch::yaml::ErrorCode;
using anch::yaml::test::expect;
using anch::yaml::test::refuse;

void
testBlock() {
  expect("- a\n- - b\n  - c\n- \n  - d\n-\n", R"(["a",["b","c"],["d"],null])");
  expect("a:\n- b\n- c\nd:\n  - e\n", R"({"a":["b","c"],"d":["e"]})");
  expect("a:\n  b:\n    c: 1\n  d: 2\ne: 3\n", R"({"a":{"b":{"c":1},"d":2},"e":3})");
  expect("- a: 1\n  b: 2\n- c: 3\n-   d: 4\n    e: 5\n", R"([{"a":1,"b":2},{"c":3},{"d":4,"e":5}])");
  expect("a: # comment\n  # comment\n  - 1\n # comment\n  - 2\n", R"({"a":[1,2]})");
  expect("  a: 1\n  b: 2\n", R"({"a":1,"b":2})");
  expect("a :\n  1\n\"b\" :\n\n  2\n", R"({"a":1,"b":2})");
  expect("a:\r\n  - 1\r\n  - 2\r\nb: 3\r\n", R"({"a":[1,2],"b":3})");
  expect("a:\r  - 1\r  - 2\rb: 3\r", R"({"a":[1,2],"b":3})");
  // Names and values without text
  expect(": a\nb:\nc: \n", R"({"":"a","b":null,"c":null})");
  // Explicit names
  expect("? a\n: b\n? c\n? d\n:\n", R"({"a":"b","c":null,"d":null})");
  expect("? |\n  a\n: - b\n  - c\n", R"({"a\n":["b","c"]})");
  expect("? \"a\n  b\"\n: c\n", R"({"a b":"c"})");
  // Properties of the object, and of its first name
  expect("!!map\n!!str 1: 2\n", R"({"1":2})");
  expect("- !!map\n  !!str 1: 2\n", R"([{"1":2}])");
}

void
testFlow() {
  expect("[]", "[]");
  expect("{}", "{}");
  expect("[[], {}, [[]], a, b, ]", R"([[],{},[[]],"a","b"])");
  expect("{a: 1, b, c: , ? d : 2, ? e, : f, }", R"({"a":1,"b":null,"c":null,"d":2,"e":null,"":"f"})");
  expect("{a: {b: [c]}, d: []}", R"({"a":{"b":["c"]},"d":[]})");
  // Objects of one field in an array
  expect("[a: 1, b, {c: 2}, ? d : 3, : 4, e: , \"f\":5]", R"([{"a":1},"b",{"c":2},{"d":3},{"":4},{"e":null},{"f":5}])");
  expect("[[: a], [b, : [c]]]", R"([[{"":"a"}],["b",{"":["c"]}]])");
  // JSON
  expect(R"({"a":1,"b":[true,null,"c"],"d":{"e":-1.5e3}})", R"({"a":1,"b":[true,null,"c"],"d":{"e":-1.5e3}})");
  expect("{'a':1, b:2, \"c\" :3}", R"({"a":1,"b:2":null,"c":3})");
  // Lines
  expect("[ # comment\n a, # comment\n\n  b\n ]", R"(["a","b"])");
  expect("{a\n b: c}", R"({"a b":"c"})");
  expect("a: {b\n  :\n  c\n  ,\n  d: e}\n", R"({"a":{"b":"c","d":"e"}})");
  expect("[\na,\nb\n]\n", R"(["a","b"])");
  expect("a: [\n  1\n]\nb: {\n}\n", R"({"a":[1],"b":{}})"); // the last bracket has the indentation of the parent
  expect("- [\n  1\n  ]\n", "[[1]]");
  // Tabulations: JSON document, line which is already indented
  expect("{\n\t\"a\": [\n\t\t1\n\t]\n}\n", R"({"a":[1]})");
  expect("a: {\n \t\"b\": 1\n}\n", R"({"a":{"b":1}})");
  refuse("a: {\n\t\"b\": 1\n}\n", "2:2");
}

void
testSyntax() {
  refuse("- [a", "1:3");
  refuse("- {a: [b]", "1:3");
  refuse("- [a, [b", "1:7");
  refuse("[a, , b]", "1:5");
  refuse("[, a]", "1:2");
  refuse("{, a}", "1:2");
  refuse("{a: 1 b: 2}", "1:8");
  refuse("[a}", "1:3");
  refuse("{a]", "1:3");
  refuse("[\"a\" b]", "1:6");
  refuse("[-]", "1:2");
  refuse("[- a]", "1:2");
  refuse("[a] b", "1:5");
  refuse("[a]]", "1:4");
  refuse("[a]#", "1:4");
  refuse("[!!str[a]]", "1:7");
  refuse("[&a[b]]", "1:4");
  refuse("[\n--- a\n]", "2:1");
  refuse("a: b: c", "1:4");
  refuse("a: - b", "1:4");
  refuse("a: 1\nb\n", "2:2");
  refuse("a: 1\n- b\n", "2:1");
  refuse("- a\nb: 1\n", "2:1");
  refuse("&a - b", "1:4");
  refuse("--- a: b", "1:5");
}

void
testIndentation() {
  refuse("a:\n  b: 1\n c: 2\n", "3:2");
  refuse("a:\n  b: 1\n   c: 2\n", "2:6"); // "1 c" is on two lines
  refuse("a:\n  b: [1]\n   c: 2\n", "3:4");
  refuse("- [a]\n - b\n", "2:2");
  refuse("a:\n  - b\n - c\n", "3:2");
  refuse(" - a\n- b\n", "2:1");
  refuse("a: [\nb]\n", "2:1");
  refuse("a:\n  b: [\n 1]\n", "3:2");
  refuse("a:\n  b: [\n    1\n ]\n", "4:2");
  // Tabulations separate tokens, but do not indent
  expect("a:\t1\n", R"({"a":1})");
  expect("-\ta\n", R"(["a"])");
  expect("\t[a]\t\n", R"(["a"])");
  expect("a:\n  \t\n  b: 1\n", R"({"a":{"b":1}})");
  refuse("\ta: 1", "1:2");
  refuse("\t- a", "1:2");
  refuse("-\t- a", "1:3");
  refuse("a:\n\tb: c", "2:2");
  refuse("a:\n  b: 1\n\tc: 2", "3:2");
  refuse("- a\n\t- b", "2:2");
}

void
testDuplicates() {
  refuse("a: 1\nb: 2\na: 3\n", "3:1", ErrorCode::DUPLICATED_FIELD);
  refuse("{a: 1, a: 2}", "1:8", ErrorCode::DUPLICATED_FIELD);
  refuse("- {a: 1, b: {c: 1, c: 2}}", "1:20", ErrorCode::DUPLICATED_FIELD);
  refuse("a: 1\n\"\\x61\": 2\n", "2:1", ErrorCode::DUPLICATED_FIELD);
  expect("a: {a: {a: 1}}\nb: [{a: 1}, {a: 2}]\n", R"({"a":{"a":{"a":1}},"b":[{"a":1},{"a":2}]})");
  // Names are compared after their conversion
  refuse("{200: a, \"200\": b}", "1:10", ErrorCode::DUPLICATED_FIELD);
  refuse("{1.0: a, 1: b}", "1:10", ErrorCode::DUPLICATED_FIELD);
  refuse("{0x10: a, 16: b}", "1:11", ErrorCode::DUPLICATED_FIELD);
  refuse("{true: a, 'true': b}", "1:11", ErrorCode::DUPLICATED_FIELD);
  refuse("{~: a, '': b}", "1:8", ErrorCode::DUPLICATED_FIELD);
  // Every pair of fields, in small and large objects
  for(std::size_t size = 2 ; size < 40 ; ++size) {
    std::string valid;
    for(std::size_t i = 0 ; i < size ; ++i) {
      valid += "f" + std::to_string(i) + ": 1\n";
    }
    anch::ut::assertThat(!anch::yaml::test::error(valid), "{} fields", size);
    for(std::size_t first = 0 ; first + 1 < size ; ++first) {
      for(std::size_t second = first + 1 ; second < size ; ++second) {
	std::string yaml;
	for(std::size_t i = 0 ; i < size ; ++i) {
	  yaml += "f" + std::to_string(i == second ? first : i) + ": 1\n";
	}
	refuse(yaml, std::to_string(second + 1) + ":1", ErrorCode::DUPLICATED_FIELD);
      }
    }
  }
  // First duplicated name of a large object
  std::string yaml;
  for(const int i : {9, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 12, 13, 14, 15, 16, 17, 18, 8, 1, 9, 8}) {
    yaml += std::to_string(i) + ": 1\n";
  }
  refuse(yaml, "19:1", ErrorCode::DUPLICATED_FIELD);
}

void
testKeys() {
  // Objects and arrays
  refuse("{[a]: b}", "1:2", ErrorCode::UNSUPPORTED);
  refuse("{{}: b}", "1:2", ErrorCode::UNSUPPORTED);
  refuse("- [a]: b", "1:3", ErrorCode::UNSUPPORTED);
  refuse("a: 1\n{b: c}: d", "2:1", ErrorCode::UNSUPPORTED);
  refuse("[[a]: b]", "1:2", ErrorCode::UNSUPPORTED);
  refuse("[[a]:b]", "1:2", ErrorCode::UNSUPPORTED);
  refuse("? [a]\n: b", "1:3", ErrorCode::UNSUPPORTED);
  refuse("? - a\n: b", "1:3", ErrorCode::UNSUPPORTED);
  refuse("? a: b\n: c", "1:3", ErrorCode::UNSUPPORTED);
  refuse("- &a [b]\n- *a : c", "2:3", ErrorCode::UNSUPPORTED);
  // Names on several lines
  refuse("- \"a\n  b\": c", "1:3");
  refuse("- 'a\n  b': c", "1:3");
  refuse("- a\n  b: c", "1:3");
  refuse("a: 1\n\"b\n  c\": d", "2:1");
  refuse("[a\n b: c]", "1:2");
  refuse("a: 1\nb\n  : c", "2:2");
  // Size
  for(const std::string character : {"a", "\u00e9"}) {
    std::string name;
    for(std::size_t i = 0 ; i < 1024 ; ++i) {
      name += character;
    }
    expect(name + ": b", "{\"" + name + "\":\"b\"}");
    expect("[" + name + ": b]", "[{\"" + name + "\":\"b\"}]");
    name += character;
    refuse("- " + name + ": b", "1:3");
    refuse("- \"" + name + "\": b", "1:3");
    refuse("a: 1\n" + name + ": b", "2:1");
    refuse("[" + name + ": b]", "1:2");
    expect("? " + name + "\n: b", "{\"" + name + "\":\"b\"}");
    expect("{" + name + ": b}", "{\"" + name + "\":\"b\"}");
  }
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH YAML collections")
    .description("Objects and arrays: styles, indentation, names of the fields")
    .add("block", testBlock)
    .add("flow", testFlow)
    .add("syntax", testSyntax)
    .add("indentation", testIndentation)
    .add("duplicates", testDuplicates)
    .add("keys", testKeys);
}

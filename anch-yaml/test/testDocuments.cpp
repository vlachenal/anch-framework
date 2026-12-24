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
 * Documents of a stream, directives, anchors and aliases
 */
#include "ut/unit.hpp"
#include "values.hpp"

using anch::yaml::ErrorCode;
using anch::yaml::test::expect;
using anch::yaml::test::refuse;

void
testDocuments() {
  for(std::string_view text : {"", "\n", " \t\n", "# comment", "# comment\n\n", "...\n", "...\n...\n", "\uFEFF"}) {
    expect(text, "");
  }
  expect("---", "null");
  expect("---\n---\n", "null\nnull");
  expect("---\n...\n---\n...\n", "null\nnull");
  expect("a\n...\n...\n# comment\n", R"("a")");
  expect("--- a\n--- b\n--- # comment\nc\n", "\"a\"\n\"b\"\n\"c\"");
  expect("a: 1\n---\n- 2\n...\n# comment\n---\n{b: 3}\n", "{\"a\":1}\n[2]\n{\"b\":3}");
  expect("a\n... # comment\nb\n", "\"a\"\n\"b\"");
  expect("--- {a: 1}\n--- |\n b\n--- 'c'\n", "{\"a\":1}\n\"b\\n\"\n\"c\"");
  // Markers are at the beginning of a line, and separated from the text
  expect("---a", R"("---a")");
  expect("- ---\n", R"(["---"])");
  expect("a\n ---\n", R"("a ---")");
  expect("....\n", R"("....")");
  // Byte order marks: beginning of the documents only
  expect("\uFEFFa: 1", R"({"a":1})");
  expect("\uFEFF# comment\n---\na\n...\n\uFEFFb\n", "\"a\"\n\"b\"");
  expect("a\n...\n# comment\n\uFEFF%YAML 1.2\n---\nb\n", "\"a\"\n\"b\"");
  expect("- \uFEFFa\n", "[\"\uFEFFa\"]");
  // Errors
  refuse("[a]\nb", "2:1");
  refuse("'a'\nb", "2:1");
  refuse("a: 1\n... b", "2:5");
  refuse("...a: 1\n... b", "2:5");
  refuse("... b", "1:5");
}

void
testDirectives() {
  expect("%YAML 1.2\n---\na", R"("a")");
  expect("%YAML 1.2 # comment\n# comment\n\n---\na", R"("a")");
  expect("%YAML 1.3\n--- a\n...\n%YAML 1.2\n--- b", "\"a\"\n\"b\"");
  expect("%NAME some parameters # comment\n%OTHER\n---\na", R"("a")");
  // YAML 1.1 is read with the rules of YAML 1.2
  expect("%YAML 1.1\n---\n[yes, 010, 0o10]", R"(["yes",10,8])");
  anch::yaml::MappingOptions options;
  options.accept_version_1_1 = false;
  expect("%YAML 1.2\n---\na", R"("a")", options);
  refuse("%YAML 1.1\n---\na", "1:1", ErrorCode::UNSUPPORTED, options);
  refuse("a\n...\n%YAML 1.1\n---\na", "3:1", ErrorCode::UNSUPPORTED, options);
  refuse("%YAML 2.0\n---\na", "1:1", ErrorCode::UNSUPPORTED);
  // Errors
  refuse("%YAML 1.2\na", "2:1");
  refuse("%YAML 1.2\n", "2:1");
  refuse("%YAML 1.2\n...\n", "2:1");
  refuse("%YAML 1.2\n%YAML 1.2\n---", "2:1");
  refuse("%YAML 1.2 a\n---", "1:11");
  refuse("%YAML # comment\n---", "1:1");
  for(std::string_view version : {"", "1", "1.", ".2", "1.x", "a", "1.2#", "1.2.3"}) {
    refuse("%YAML " + std::string(version) + "\n---", "1:1");
  }
}

void
testTagDirectives() {
  expect("%TAG !e! tag:yaml.org,2002:\n---\n!e!int \"1\"", "1");
  expect("%TAG !e! tag:yaml.org,2002:i\n---\n!e!nt \"1\"", "1");
  expect("%TAG !! tag:example.com,2000:\n---\n!!int \"1\"", R"("1")");
  expect("%TAG ! tag:yaml.org,2002:\n---\n!int \"1\"", "1");
  expect("%TAG !e! !local-\n---\n!e!int \"1\"", R"("1")");
  expect("%TAG !a! tag:a,2000:\n%TAG !b! tag:yaml.org,2002:\n---\n[!a!int \"1\", !b!int \"1\"]", R"(["1",1])");
  // They are the ones of the next document only
  refuse("%TAG !e! tag:a,2000:\n---\n!e!a b\n---\n!e!a b", "5:1");
  // Errors
  refuse("%TAG !e! a\n%TAG !e! b\n---", "2:1");
  for(std::string_view parameters : {"", "!e!", "e a", "!e a", "!e_! a", "!e! {a", "!e! a\\"}) {
    refuse("%TAG " + std::string(parameters) + "\n---", "1:1");
  }
  refuse("%TAG !e! a b\n---", "1:12");
}

void
testAnchors() {
  expect("- &a b\n- *a\n", R"(["b","b"])");
  expect("[&a 1, *a, &b ~, *b, &c 'x y', *c, &d , *d]", R"([1,1,null,null,"x y","x y",null,null])");
  expect("a: &x {b: 1}\nc: *x\nd: [*x, *x]\n", R"({"a":{"b":1},"c":{"b":1},"d":[{"b":1},{"b":1}]})");
  expect("- &a\n- *a\n- &b\n  c: 1\n- *b\n- &d !!str 1\n- *d\n- !!str &e 1\n- *e\n",
	 R"([null,null,{"c":1},{"c":1},"1","1","1","1"])");
  // Names of fields
  expect("&a k: v\nl: *a\n", R"({"k":"v","l":"k"})");
  expect("- &a k\n- *a : 1\n- {*a : 2, l: *a }\n- [*a : 3]\n- ? *a\n  : 4\n",
	 R"(["k",{"k":1},{"k":2,"l":"k"},[{"k":3}],{"k":4}])");
  expect("- &a 1.50\n- *a : *a\n", R"([1.50,{"1.5":1.50}])");
  // Properties before a line break are the ones of the object
  expect("- &a\n  &b k: v\n- *a\n- *b\n", R"([{"k":"v"},{"k":"v"},"k"])");
  // The last node which has the name
  expect("- &a 1\n- *a\n- &a [2]\n- *a\n- [&a 3, *a]\n- *a\n", "[1,1,[2],[2],[3,3],3]");
  expect("- &a [&a 1, *a]\n- *a\n", "[[1,1],1]");
  // Aliases in anchored nodes
  expect("- &a [1, &b {c: 2}]\n- *a\n- *b\n- &d [*a, *b]\n- *d\n",
	 R"([[1,{"c":2}],[1,{"c":2}],{"c":2},[[1,{"c":2}],{"c":2}],[[1,{"c":2}],{"c":2}]])");
  // Decoded texts
  expect("- &a \"x\\ty\"\n- \"z\\tt\"\n- *a\n- &b 0x10\n- 0x11\n- *b\n", R"(["x\ty","z\tt","x\ty",16,17,16])");
  expect("- &a |-\n  a\n- |-\n  b\n- *a\n- &b \"\\\n  \"\n- *b\n", R"(["a","b","a","",""])");
  expect("- &a [\"x\\ty\", 0x10, 'it''s', {\"\\x61\": b\n  c}]\n- *a\n",
	 R"([["x\ty",16,"it's",{"a":"b c"}],["x\ty",16,"it's",{"a":"b c"}]])");
  // << is an ordinary name
  expect("- &a {b: 1}\n- <<: *a\n  c: 2\n", R"([{"b":1},{"<<":{"b":1},"c":2}])");
  // Names of anchors
  expect("[&a: b, *a: ]", R"(["b","b"])");
  expect("- &\u00e9*&!'\" b\n- *\u00e9*&!'\"\n", R"(["b","b"])");
  // Errors
  refuse("*a", "1:1");
  refuse("- [b, *a]", "1:7");
  refuse("a: &a [*a]", "1:8");
  refuse("a: &a\n  b: *a", "2:6");
  refuse("- &a b\n---\n*a", "3:1");
  refuse("- &b 1\n- &a *b", "2:3");
  refuse("- &b 1\n- !!int *b", "2:3");
  refuse("- &b 1\n- &a\n  *b", "2:3");
  refuse("- & a", "1:3");
  refuse("- *", "1:3");
  refuse("- &a &b c", "1:6");
  refuse("- &a\n  &b c", "2:3");
  refuse("- &a b\n- *a c", "2:6");
  refuse("- &a b\n- *a\n  c", "3:3");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH YAML documents")
    .description("Documents, directives, anchors and aliases")
    .add("documents", testDocuments)
    .add("directives", testDirectives)
    .add("tag-directives", testTagDirectives)
    .add("anchors", testAnchors);
}

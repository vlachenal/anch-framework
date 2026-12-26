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
 * YAML configuration files: values, sections, arrays and errors
 */
#include "conf/configuration.hpp"
#include "conf/parsers.hpp"
#include "ini/parserError.hpp"

#include <unistd.h>

#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <string_view>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::conf::ConfError;
using anch::conf::Configuration;
using anch::conf::Parsers;
using anch::conf::Section;

namespace {

  using Values = std::map<std::string, std::string, std::less<>>;

  /*! File of the tests, by process: they can run at the same time */
  const std::filesystem::path FILE_PATH = std::format("test-{}.yaml", ::getpid());

  void
  cleanup() {
    std::filesystem::remove(FILE_PATH);
  }

  /*! Add the values of a file to a section */
  void
  merge(std::string_view yaml, Section& section) {
    std::ofstream(FILE_PATH, std::ios::binary) << yaml;
    Parsers::getInstance().getParser("yaml")(FILE_PATH, section);
  }

  /*! Check the values of a section, by path */
  void
  check(const Section& section, const Values& expected, std::string_view yaml) {
    anch::ut::assertThat(section.getAllValues() == expected, "Unexpected values for '{}': {}", yaml, section.debug());
  }

  /*! Check the values of a file, by path */
  void
  expect(std::string_view yaml, const Values& expected) {
    Section section;
    merge(yaml, section);
    check(section, expected, yaml);
  }

  /*! Check the error raised by a function */
  void
  expectError(const std::function<void()>& function, ConfError::ErrorCode code, std::string_view message) {
    try {
      function();
    } catch(const ConfError& error) {
      anch::ut::assertThat(error.getErrorCode() == code && std::string_view(error.what()).contains(message),
			   "'{}' expected, '{}' found", message, error.what());
      return;
    }
    anch::ut::assertThat(false, "'{}' expected", message);
  }

  /*! Check the error of a file: its path, the position and the message */
  void
  refuse(std::string_view yaml, std::string_view error) {
    Section section;
    expectError([yaml, &section]() { merge(yaml, section); }, ConfError::ErrorCode::PARSING_ERROR,
		std::format("PARSING_ERROR: {}: {}", FILE_PATH.string(), error));
  }

}

void
testValues() {
  // Texts of the file
  expect("a: 007\nb: 0x1F\nc: 1.10\nd: +1\ne: True\nf: yes\ng: 2026-12-26\nh: .5\ni: 1E3\n",
	 {{"a", "007"}, {"b", "0x1F"}, {"c", "1.10"}, {"d", "+1"}, {"e", "True"}, {"f", "yes"}, {"g", "2026-12-26"},
	  {"h", ".5"}, {"i", "1E3"}});
  expect("a: b c # comment\nb: a#b;c\nc: '%d: #1'\nd: \"a\\tb\"\ne: |\n  1\n  2\nf: >-\n  1\n  2\n",
	 {{"a", "b c"}, {"b", "a#b;c"}, {"c", "%d: #1"}, {"d", "a\tb"}, {"e", "1\n2\n"}, {"f", "1 2"}});
  // Empty values
  expect("a:\nb: ~\nc: null\nd: ''\n", {{"a", ""}, {"b", ""}, {"c", ""}, {"d", ""}});
  // Placeholders are resolved when all the files have been read
  expect("a: ${env=HOST|localhost}\nb: http://${conf=a}:${conf=c}/\n",
	 {{"a", "${env=HOST|localhost}"}, {"b", "http://${conf=a}:${conf=c}/"}});
  // Types are chosen by the application
  Section section;
  merge("integer: 8080\nboolean: True\nreal: 1.10\nhexadecimal: 0x1F\n", section);
  anch::ut::assertTrue(section.getValue<uint16_t>("integer") == 8080, "Unexpected integer");
  anch::ut::assertTrue(section.getValue<bool>("boolean") == true, "Unexpected boolean");
  anch::ut::assertTrue(section.getValue<double>("real") == 1.1, "Unexpected real");
  try {
    section.getValue<int32_t>("hexadecimal");
    anch::ut::fail("0x1F is not an integer in a configuration");
  } catch(const anch::ini::ParserError& error) {
    anch::ut::assertThat(error.getErrorCode() == anch::ini::ParserError::ErrorCode::BAD_CAST, "{}", error.what());
  }
}

void
testSections() {
  expect("a:\n  b:\n    c: 1\n  d: 2\ne: {f: 3}\n", {{"a.b.c", "1"}, {"a.d", "2"}, {"e.f", "3"}});
  // Names which are paths
  expect("a.b: 1\na:\n  c.d: 2\n  e: 3\nf.g:\n  h.i: 4\n'j.k': 5\n",
	 {{"a.b", "1"}, {"a.c.d", "2"}, {"a.e", "3"}, {"f.g.h.i", "4"}, {"j.k", "5"}});
  // Names are not converted
  expect("anch::log: {x: 1}\n007: 2\nTrue: 3\nnull: 4\n1.10: 5\n",
	 {{"anch::log.x", "1"}, {"007", "2"}, {"True", "3"}, {"null", "4"}, {"1.10", "5"}});
  // Aliases
  expect("a: &a {b: 1, c: &c [2, 3]}\nd: *a\ne: *c\nf: &f 007\ng: *f\n",
	 {{"a.b", "1"}, {"a.c", "2,3"}, {"d.b", "1"}, {"d.c", "2,3"}, {"e", "2,3"}, {"f", "007"}, {"g", "007"}});
  // Section without value
  Section section;
  merge("a: {}\n", section);
  anch::ut::assertTrue(section.getSections().contains("a") && section.getValues().empty(), "Empty section expected");
}

void
testArrays() {
  expect("a: [x, y]\nb:\n  - x\n  - 'y z'\n  - 007\n", {{"a", "x,y"}, {"b", "x,y z,007"}});
  expect("a: [x]\nb: []\nc: [x, ~, y]\nd: [\"${env=X|y}\", z]\n",
	 {{"a", "x"}, {"b", ""}, {"c", "x,,y"}, {"d", "${env=X|y},z"}});
}

void
testMerge() {
  Section section;
  merge("a: {b: 1, c: 2}\nd: [x, y, z]\ne: 3\n", section);
  // Objects are merged, values and arrays are replaced
  merge("a: {c: 4, f: 5}\nd: [w]\ne:\n", section);
  const Values expected = {{"a.b", "1"}, {"a.c", "4"}, {"a.f", "5"}, {"d", "w"}, {"e", ""}};
  check(section, expected, "merged files");
  for(const std::string_view empty : {"", "# comment\n", "---\n", "---\n# comment\n...\n", "~", "{}", "\uFEFF"}) {
    merge(empty, section);
    check(section, expected, empty);
  }
}

void
testErrors() {
  refuse("a: 1\nb: [2\n", "line 2, column 4: end of a flow collection is missing");
  refuse("a: 1\nb: 2\na: 3\n", "line 3, column 1: field 'a' is duplicated");
  for(const std::string_view root : {"- a\n", "a=1\n", "[a]"}) {
    refuse(root, "line 1, column 1: the root of a configuration file must be an object");
  }
  refuse("a: 1\n---\nb: 2\n", "line 3, column 1: several documents are not supported in a configuration file");
  refuse("a: &a {b: 1}\nc:\n  <<: *a\n", "line 3, column 3: merge keys ('<<') are not supported");
  refuse("a:\n  - b: 1\n", "line 2, column 5: objects and arrays are not supported in an array");
  refuse("a: [b, [c]]", "line 1, column 8: objects and arrays are not supported in an array");
  refuse("a: [b, 'c,d']", "line 1, column 8: ',' is not supported in the values of an array: it separates them");
  // The file can not be read (a directory can be opened)
  for(const std::string path : {"missing.yaml", "."}) {
    Section section;
    expectError([&path, &section]() { Parsers::getInstance().getParser("yml")(path, section); },
		ConfError::ErrorCode::NOT_READABLE, "Can not read " + path);
  }
}

void
testParsers() {
  // The parsers of the framework can not be replaced
  for(const std::string extension : {"yaml", "yml", "ini", "conf", "cnf", "properties"}) {
    expectError([&extension]() {
      Parsers::getInstance().registerParser([](const std::filesystem::path&, Section&) {}, {extension});
    }, ConfError::ErrorCode::PARSER_PROTECTED, extension);
  }
  expectError([]() { Configuration::loader().name("missing").load(); }, ConfError::ErrorCode::CONF_NOT_FOUND,
	      "File missing has not been found with registered extensions (cnf, conf, ini, properties, yaml, yml)");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH conf YAML unit tests")
    .description("Test YAML configuration files")
    .uninitialize(cleanup)
    .add("values", testValues)
    .add("sections", testSections)
    .add("arrays", testArrays)
    .add("merge", testMerge)
    .add("errors", testErrors)
    .add("parsers", testParsers)
    ;
}

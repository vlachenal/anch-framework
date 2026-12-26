/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2025 Vincent Lachenal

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
#include <iostream>
#include <map>
#include <string>

#include "ini/parser.hpp"
#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::ini::ParserError;


anch::ini::Section section;

void
startup() {
  std::cout << "Parse file" << std::endl;
  std::string file = "test.ini";
  section = anch::ini::parse(file);
  std::cout << section.debug() << std::endl;
  std::cout << "File has been parsed" << std::endl;
}

void
getValFromRoot() {
  std::cout << "Execute getValFromRoot" << std::endl;
  auto val = section.getValue<std::string>("toto");
  anch::ut::assertTrue(val.has_value(), "toto not found");
  std::cout << "toto=" << val.value() << std::endl;
}

void
getValInSub() {
  std::cout << "Execute getValInSub" << std::endl;
  anch::ut::assertTrue(section.getSections().contains("TOTO"));
  auto val = section.getValue<std::string>("TOTO.toto");
  anch::ut::assertTrue(val.has_value(), "toto not found");
  std::cout << "TOTO/toto=" << val.value() << std::endl;
}

void
getValSubInSub() {
  std::cout << "Execute getValSubInSub" << std::endl;
  anch::ut::assertTrue(section.getSections().contains("TOTO"));
  auto sec = section.getSections().find("TOTO")->second;
  anch::ut::assertTrue(sec.getSections().contains("tata"));
  auto val = section.getValue<std::string>("TOTO.tata.tyty");
  anch::ut::assertTrue(val.has_value(), "tyty not found");
  std::cout << "TOTO/tata/tyty=" << val.value() << std::endl;
}

void
getValInSubSub() {
  std::cout << "Execute getPlopPlipPlup" << std::endl;
  anch::ut::assertTrue(section.getSections().contains("plop"));
  auto sec = section.getSections().find("plop")->second;
  anch::ut::assertTrue(sec.getSections().contains("plip"));
  auto val = section.getValue<std::string>("plop.plip.plup");
  anch::ut::assertTrue(val.has_value(), "plup not found");
  std::cout << "plop/plip/plup=" << val.value() << std::endl;
}

void
getInt16() {
  std::cout << "Execute getInt16" << std::endl;
  auto val = section.getValue<int16_t>("conv.int16");
  anch::ut::assertTrue(val.has_value(), "conv/int16 not found");
  std::cout << "conv/int16=" << val.value() << std::endl;
}

void
getInt32() {
  std::cout << "Execute getInt32" << std::endl;
  auto val = section.getValue<int32_t>("conv.int32");
  anch::ut::assertTrue(val.has_value(), "conv/int32 not found");
  std::cout << "conv/int32=" << val.value() << std::endl;
}

void
getInt64() {
  std::cout << "Execute getInt64" << std::endl;
  auto val = section.getValue<int64_t>("conv.int64");
  anch::ut::assertTrue(val.has_value(), "conv/int64 not found");
  std::cout << "conv/int64=" << val.value() << std::endl;
}

void
getUInt16() {
  std::cout << "Execute getUInt16" << std::endl;
  auto val = section.getValue<int16_t>("conv.uint16");
  anch::ut::assertTrue(val.has_value(), "conv/uint16 not found");
  std::cout << "conv/uint16=" << val.value() << std::endl;
}

void
getUInt32() {
  std::cout << "Execute getUInt32" << std::endl;
  auto val = section.getValue<int32_t>("conv.uint32");
  anch::ut::assertTrue(val.has_value(), "conv/uint32 not found");
  std::cout << "conv/uint32=" << val.value() << std::endl;
}

void
getUInt64() {
  std::cout << "Execute getUInt64" << std::endl;
  auto val = section.getValue<int64_t>("conv.uint64");
  anch::ut::assertTrue(val.has_value(), "conv/uint64 not found");
  std::cout << "conv/uint64=" << val.value() << std::endl;
}

void
getFloat() {
  std::cout << "Execute getFloat" << std::endl;
  auto val = section.getValue<float>("conv.float");
  anch::ut::assertTrue(val.has_value(), "conv/float not found");
  anch::ut::assertThat(anch::ut::equals("val", (float)123.456, val.value()), "Value {} should be equals to 123.456", val.value());
  std::cout << "conv/float=" << val.value() << std::endl;
}

void
getDouble() {
  std::cout << "Execute getDouble" << std::endl;
  auto val = section.getValue<double>("conv.double");
  anch::ut::assertTrue(val.has_value(), "conv/double not found");
  anch::ut::assertThat(anch::ut::equals("val", 123.4567890123, val.value()), "Value {} should be equals to 123.4567890123", val.value());
  std::cout << "conv/double=" << val.value() << std::endl;
}

void
getBool() {
  std::cout << "Execute getBool" << std::endl;
  auto val = section.getValue<bool>("conv.bool");
  anch::ut::assertTrue(val.has_value(), "conv/bool not found");
  anch::ut::assertTrue(val.value(), "conv/bool should be true");
  std::cout << "conv/bool=" << val.value() << std::endl;
}


void
getNumFailRange() {
  std::cout << "Execute getNumFailRange" << std::endl;
  try {
    section.getValue<int16_t>("conv.int64");
    anch::ut::fail("This test should have failed");
  } catch(const ParserError& e) {
    std::cout << e.what() << std::endl;
    anch::ut::assertThat(e.getErrorCode() == ParserError::ErrorCode::BAD_CAST, "Error code should be BAD_CAST");
  }
}

void
getNumFailInvalid() {
  std::cout << "Execute getNumFailInvalid" << std::endl;
  try {
    section.getValue<uint16_t>("conv.int16");
    anch::ut::fail("This test should have failed");
  } catch(const ParserError& e) {
    std::cout << e.what() << std::endl;
    anch::ut::assertThat(e.getErrorCode() == ParserError::ErrorCode::BAD_CAST, "Error code should be BAD_CAST");
  }
}

void
getNumFailIncomplete() {
  std::cout << "Execute getNumFailIncomplete" << std::endl;
  try {
    section.getValue<uint16_t>("conv.double");
    anch::ut::fail("This test should have failed");
  } catch(const ParserError& e) {
    std::cout << e.what() << std::endl;
    anch::ut::assertThat(e.getErrorCode() == ParserError::ErrorCode::BAD_CAST, "Error code should be BAD_CAST");
  }
}

void
commentedKeyValue() {
  std::cout << "Execute commentedKeyValue" << std::endl;
  anch::ut::assertTrue(section.getSections().contains("comments"), "comments section not found");
  const anch::ini::Section& sec = section.getSections().find("comments")->second;
  for(const auto& [key, value] : sec.getValues()) {
    std::cout << "comments/" << key << '=' << value << std::endl;
  }
  anch::ut::assertThat(sec.getValues().size() == 1, "Commented lines should be ignored: {} values found instead of 1", sec.getValues().size());
  anch::ut::assertTrue(sec.getSections().empty(), "Commented lines should not create sections");
  auto val = section.getValue<std::string>("comments.kept");
  anch::ut::assertTrue(val.has_value(), "comments/kept not found");
  anch::ut::assertThat(val.value() == "1", "comments/kept is '{}' instead of '1'", val.value());
}

void
emptyValue() {
  std::cout << "Execute emptyValue" << std::endl;
  for(const std::string key : {"empty.none", "empty.spaces", "empty.comment"}) {
    auto val = section.getValue<std::string>(key);
    anch::ut::assertThat(val.has_value(), "{} not found", key);
    anch::ut::assertThat(val.value().empty(), "{} is '{}' instead of empty", key, val.value());
  }
  auto val = section.getValue<std::string>("empty.filled");
  anch::ut::assertTrue(val.has_value(), "empty/filled not found");
  anch::ut::assertThat(val.value() == "x", "empty/filled is '{}' instead of 'x'", val.value());
}


void
keySpaces() {
  std::cout << "Execute keySpaces" << std::endl;
  for(const std::string key : {"keys.spaced", "keys.tabbed", "keys.dotted.key", "keys.inner space", "TATA.tata"}) {
    auto val = section.getValue<std::string>(key);
    anch::ut::assertThat(val.has_value(), "{} not found", key);
    anch::ut::assertThat(val.value() == "value" || val.value() == "tutu", "{} is '{}'", key, val.value());
  }
  anch::ut::assertThat(!section.getValue<std::string>("keys.spaced ").has_value(), "'keys.spaced ' should not exist");
}

void
boolValues() {
  std::cout << "Execute boolValues" << std::endl;
  anch::ut::assertThat(section.getValue<bool>("bools.lower") == true, "bools/lower should be true");
  anch::ut::assertThat(section.getValue<bool>("bools.upper") == true, "bools/upper should be true");
  anch::ut::assertThat(section.getValue<bool>("bools.mixed") == false, "bools/mixed should be false");
  anch::ut::assertThat(!section.getValue<bool>("bools.missing").has_value(), "bools/missing should not exist");
  anch::ut::assertThat(section.getValue<bool>("bools.missing", true), "bools/missing default value should be returned");
}

void
boolInvalid() {
  std::cout << "Execute boolInvalid" << std::endl;
  for(const std::string key : {"bools.one", "bools.yes", "bools.typo", "bools.empty"}) {
    try {
      section.getValue<bool>(key);
      anch::ut::fail("This test should have failed");
    } catch(const ParserError& e) {
      std::cout << e.what() << std::endl;
      anch::ut::assertThat(e.getErrorCode() == ParserError::ErrorCode::BAD_CAST, "Error code should be BAD_CAST for {}", key);
    }
  }
}


void
inlineComment() {
  std::cout << "Execute inlineComment" << std::endl;
  const std::map<std::string, std::string> expected = {
    {"inline.color", "#ff0000"},
    {"inline.url", "http://host/page#anchor"},
    {"inline.list", "a;b;c"},
    {"inline.spaced", "value"},
    {"inline.tabbed", "value"},
    {"inline.escaped", "a ;b #c"},
    {"inline.start", ""},
    {"inline.glued", ";not a comment"}
  };
  for(const auto& [key, value] : expected) {
    auto val = section.getValue<std::string>(key);
    anch::ut::assertThat(val.has_value(), "{} not found", key);
    anch::ut::assertThat(val.value() == value, "{} is '{}' instead of '{}'", key, val.value(), value);
  }
}

void
multilineValue() {
  std::cout << "Execute multilineValue" << std::endl;
  const std::map<std::string, std::string> expected = {
    {"multiline.value", "firstsecond"},
    {"multiline.commented", "first"},
    {"multiline.after", "x"}
  };
  for(const auto& [key, value] : expected) {
    auto val = section.getValue<std::string>(key);
    anch::ut::assertThat(val.has_value(), "{} not found", key);
    anch::ut::assertThat(val.value() == value, "{} is '{}' instead of '{}'", key, val.value(), value);
  }
}

void
notReadable() {
  std::cout << "Execute notReadable" << std::endl;
  for(const std::string path : {"missing.ini", "."}) { // a directory can be opened, but not read
    try {
      anch::ini::parse(path);
      anch::ut::fail("This test should have failed");
    } catch(const ParserError& e) {
      std::cout << e.what() << std::endl;
      anch::ut::assertThat(e.getErrorCode() == ParserError::ErrorCode::NOT_READABLE, "Error code should be NOT_READABLE for {}", path);
    }
  }
}

void
allValues() {
  std::cout << "Execute allValues" << std::endl;
  anch::ini::Section root;
  root.putValue("key", "root");
  root.section("sub").putValue("key", "sub").section("sub").putValue("key", "subsub");
  root.section("empty");
  const std::map<std::string, std::string, std::less<>> expected = {
    {"key", "root"},
    {"sub.key", "sub"},
    {"sub.sub.key", "subsub"}
  };
  anch::ut::assertTrue(root.getAllValues() == expected, "Unexpected values of the root section");
  for(const auto& [path, value] : section.getAllValues()) {
    anch::ut::assertThat(section.getValue<std::string>(path) == value, "{} is not the path of '{}'", path, value);
  }
  anch::ut::assertTrue(section.getAllValues().contains("plop.plip.plup"), "plop.plip.plup not found");
}


void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH INI unit tests")
    .description("Test AnCH INI library")
    .initialize(startup)
    .add("parser-root-val", getValFromRoot)
    .add("parser-root-sub-val", getValInSub)
    .add("parser-root-sub-keysub-val", getValSubInSub)
    .add("parser-root-subsub-val", getValInSubSub)
    .add("parser-int16", getInt16)
    .add("parser-int32", getInt32)
    .add("parser-int64", getInt64)
    .add("parser-uint16", getUInt16)
    .add("parser-uint32", getUInt32)
    .add("parser-uint64", getUInt64)
    .add("parser-float", getFloat)
    .add("parser-double", getDouble)
    .add("parser-bool", getBool)
    .add("parser-num-range", getNumFailRange)
    .add("parser-num-invalid", getNumFailInvalid)
    .add("parser-num-incomplete", getNumFailIncomplete)
    .add("parser-comment-keyval", commentedKeyValue)
    .add("parser-empty-value", emptyValue)
    .add("parser-key-spaces", keySpaces)
    .add("parser-bool-values", boolValues)
    .add("parser-bool-invalid", boolInvalid)
    .add("parser-inline-comment", inlineComment)
    .add("parser-multiline", multilineValue)
    .add("parser-not-readable", notReadable)
    .add("parser-all-values", allValues)
    ;
}

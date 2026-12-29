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
// JSON values of any type and structure: anch::json::Value, Object and Number
#include "json/json.hpp"
#include "json/value.hpp"
#include "val/validation.hpp"

#include <array>
#include <cstdint>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::json::Array;
using anch::json::ErrorCode;
using anch::json::MappingError;
using anch::json::Number;
using anch::json::Object;
using anch::json::Value;

namespace {

  struct Event {
    std::string type;
    Value data;
    std::optional<Value> previous;
    Object labels;
    Number amount;
    std::vector<Value> items;
    std::map<std::string, Value> byName;
  };

}

template<>
struct anch::Mapping<Event> {
  static void
  registerObject(anch::ObjectMapper<Event> auto& mapper) {
    mapper
      .registerField("type", &Event::type)
      .registerField("data", &Event::data, anch::val::required)
      .registerField("previous", &Event::previous)
      .registerField("labels", &Event::labels)
      .registerField("amount", &Event::amount)
      .registerField("items", &Event::items)
      .registerField("byName", &Event::byName)
      ;
  }
};

namespace {

  // Options of documents with spaces
  anch::json::MappingOptions
  lenient() {
    anch::json::MappingOptions options;
    options.deserialize_max_discard_char = -1;
    return options;
  }

  void
  checkError(std::string_view json, const anch::json::MappingOptions& options, ErrorCode code, std::string_view path) {
    try {
      anch::json::parse(json, options);
    } catch(const MappingError& error) {
      anch::ut::assertThat(error.getErrorCode() == code && error.getPath() == path, "{}: unexpected error '{}' at '{}'",
			   json.substr(0, 100), error.what(), error.getPath());
      return;
    }
    anch::ut::fail("Error expected for " + std::string(json.substr(0, 100)));
  }

  void
  checkWritten(const Value& value, std::string_view expected) {
    const std::string json = anch::json::serialize(value);
    anch::ut::assertThat(json == expected, "Unexpected JSON {} ; expected {}", json, expected);
  }

  // Object of <count> fields: {"f0":0,"f1":1,...}
  Object
  manyFields(int count) {
    Object object;
    for(int i = 0 ; i < count ; ++i) {
      object.set("f" + std::to_string(i), i);
    }
    return object;
  }

  // Check that each field is found by its name, and that another one is not
  void
  checkFields(const Object& object) {
    for(const anch::json::Field& field : object.fields()) {
      anch::ut::assertThat(object.find(field.name) == &field.value, "Field {} is not found among {}", field.name,
			   object.fields().size());
    }
    anch::ut::assertTrue(object.find("unknown") == nullptr && object.find("") == nullptr, "Unknown fields are not found");
  }

}

void
testTypes() {
  const Value value = anch::json::parse(R"([null,true,false,12.50,"\u00e9\n",[1,2],{"a":{"b":3}}])");
  const Array* const items = value.array();
  anch::ut::assertTrue(items != nullptr && items->size() == 7, "Array of 7 items");
  // Only the accessor of the type gives something
  for(std::size_t i = 0 ; i < items->size() ; ++i) {
    const Value& item = (*items)[i];
    const std::array<bool, 6> types{item.isNull(), item.boolean() != nullptr, item.number() != nullptr, item.text() != nullptr,
      item.array() != nullptr, item.object() != nullptr};
    constexpr std::array<std::size_t, 7> EXPECTED{0, 1, 1, 2, 3, 4, 5};
    for(std::size_t type = 0 ; type < types.size() ; ++type) {
      anch::ut::assertThat(types[type] == (type == EXPECTED[i]), "Item {}: unexpected type {}", i, type);
    }
    anch::ut::assertTrue(value.find(i) == &item, "Item found by its index");
  }
  anch::ut::assertTrue(*value.find(1)->boolean() && !*value.find(2)->boolean(), "Booleans");
  anch::ut::assertTrue(value.find(3)->number()->text() == "12.50", "Number as it is written");
  anch::ut::assertTrue(*value.find(4)->text() == "\xC3\xA9\n", "Decoded string");
  anch::ut::assertTrue(value.find(6)->find("a")->find("b")->number()->to<int>() == 3, "Nested field");
  anch::ut::assertTrue(value.find(7) == nullptr && value.find("a") == nullptr && value.find(6)->find("b") == nullptr
		       && value.find(6)->find(0) == nullptr && value.find(0)->find("a") == nullptr, "Values which do not exist");
  anch::ut::assertTrue(Value().isNull() && Value(nullptr).isNull(), "Null values");
  static_assert(std::is_nothrow_move_constructible_v<Value> && std::is_nothrow_move_assignable_v<Value>);
  static_assert(!std::is_constructible_v<Value, int*> && !std::is_constructible_v<Value, char>,
		"Not converted to a boolean or a number");
}

void
testInvalid() {
  const anch::json::MappingOptions options = lenient();
  for(const char* json : {
      "", " ", "nul", "nulls", "True", "tru", "falsy", "undefined", "NaN", "Infinity", "-", "+1", ".5", "1.", "01", "-01", "1e",
      "1e+", "1.e1", "0x1", "1 2", "1,", "\"a", "\"\\x\"", "'a'", "[1", "[1 2]", "]", "{", "{\"a\"}", "{\"a\":1",
      "{\"a\" 1}", "{,}", "{\"a\":1,}", "{a:1}", "{1:1}", "}", "{} {}", "// comment\n1"}) {
    checkError(json, options, ErrorCode::INVALID_FORMAT, "");
  }
  // A '\0' character is not the end of data
  using namespace std::string_view_literals;
  for(const std::string_view json : {"1\0"sv, "{\"a\":1}\0{"sv, "[1] \0"sv, "[1\0]"sv, "\"a\0b\""sv, "\0[]"sv}) {
    checkError(json, options, ErrorCode::INVALID_FORMAT, "");
  }
  // The path is the one of the value in error: a separator or the name of a field are not in this value
  checkError("[", options, ErrorCode::INVALID_FORMAT, "/0");
  checkError("[,1]", options, ErrorCode::INVALID_FORMAT, "/0");
  checkError("[1,]", options, ErrorCode::INVALID_FORMAT, "/1");
  checkError("[1,,2]", options, ErrorCode::INVALID_FORMAT, "/1");
  checkError(R"({"a":})", options, ErrorCode::INVALID_FORMAT, "/a");
  checkError("[1,[2,x]]", options, ErrorCode::INVALID_FORMAT, "/1/1");
  checkError(R"({"a":[{"b":1},{"c/d~e":tru}]})", options, ErrorCode::INVALID_FORMAT, "/a/1/c~1d~0e");
  checkError(R"({"a":{"b":[1 2]}})", options, ErrorCode::INVALID_FORMAT, "/a/b");
  checkError(R"({"a":{"b":1 "c":2}})", options, ErrorCode::INVALID_FORMAT, "/a");
  checkError(R"({"a":1,"b":01})", options, ErrorCode::INVALID_FORMAT, "/b");
  try {
    anch::json::parse(R"({"a":[1,2,x]})");
    anch::ut::fail("Error expected");
  } catch(const MappingError& error) {
    anch::ut::assertThat(std::string_view(error.what()).starts_with("/a/2: Unexpected character 'x'"),
			 "Unexpected message {}", error.what());
  }
}

void
testOptions() {
  // Spaces: refused by default, as by the other readers
  checkError(R"({"a": 1})", {}, ErrorCode::POTENTIAL_OVERFLOW, "/a");
  anch::ut::assertTrue(anch::json::parse(" {\n\t\"a\" : [ 1 , 2 ] }\r\n ", lenient()) == anch::json::parse(R"({"a":[1,2]})"),
		       "Spaces");
  // Depth
  anch::json::MappingOptions options;
  options.max_depth = 3;
  anch::ut::assertTrue(anch::json::parse(R"([{"a":[1]}])", options).resolve("/0/a/0") != nullptr, "3 levels");
  checkError(R"([{"a":[[1]]}])", options, ErrorCode::POTENTIAL_OVERFLOW, "/0/a/0");
  checkError(R"([[{"a":{}}]])", options, ErrorCode::POTENTIAL_OVERFLOW, "/0/0/a");
  checkError(std::string(100000, '['), {}, ErrorCode::POTENTIAL_OVERFLOW, [] {
    std::string path;
    for(int i = 0 ; i < 512 ; ++i) {
      path += "/0";
    }
    return path;
  }());
  // Payload
  options = {};
  options.max_payload = 10;
  anch::ut::assertTrue(anch::json::parse("[1,2,3,45]", options).array()->size() == 4, "10 characters");
  checkError("[1,2,3,456]", options, ErrorCode::PAYLOAD_TOO_LARGE, "");
  // Values across buffer refills
  const std::string json = R"({"name":"\u00e9l\u00e9phant \ud83d\ude00","list":[-12.5e+10,true,false,null,{"empty":[]}],"o":{}})";
  const Value expected = anch::json::parse(json);
  options = {};
  for(options.buffer_size = 1 ; options.buffer_size <= json.size() + 1 ; ++options.buffer_size) {
    anch::ut::assertThat(anch::json::parse(json, options) == expected, "Unexpected value with buffers of {} characters",
			 options.buffer_size);
  }
}

void
testNumberText() {
  for(const char* text : {
      "0", "-0", "10.00", "1E5", "1e+05", "-1.50e-3", "123456789012345678901234567890.123456789", "1e999999999999999999999"}) {
    anch::ut::assertThat(anch::json::parse(text).number()->text() == text && Number(text).text() == text, "{} is changed", text);
    checkWritten(anch::json::parse(text), text);
  }
  for(const char* text : {"", "-", "+1", "01", "1.", ".1", "1e", "1e+", " 1", "1 ", "0x1", "inf", "nan", "1,5", "--1", "1.2.3"}) {
    try {
      Number number(text);
      anch::ut::fail("Number expected to be refused: '" + std::string(text) + "'");
    } catch(const std::invalid_argument&) {
      // Expected
    }
  }
  // Numbers of C++
  anch::ut::assertTrue(Number().text() == "0" && Number(-12).text() == "-12" && Number(int8_t{-5}).text() == "-5", "Integers");
  anch::ut::assertTrue(Number(std::numeric_limits<uint64_t>::max()).text() == "18446744073709551615", "Greatest integer");
  anch::ut::assertTrue(Number(0.1).text() == "0.1" && Number(0.1F).text() == "0.1" && Number(1.0).text() == "1"
		       && Number(-2.5L).text() == "-2.5", "Shortest text of floating point numbers");
  anch::ut::assertTrue(Number(1e300).text() == "1e+300" && Number(5e-324).to<double>() == 5e-324, "Great and small numbers");
  constexpr double INFINITE = std::numeric_limits<double>::infinity();
  for(const double value : {INFINITE, -INFINITE, std::numeric_limits<double>::quiet_NaN()}) {
    try {
      Value number(value);
      anch::ut::fail("Infinite values and NaN are not JSON numbers");
    } catch(const std::invalid_argument&) {
      // Expected
    }
  }
}

void
testNumberComparison() {
  // Equal numbers, in increasing order
  const std::vector<std::vector<const char*>> groups{
    {"-1e999999999999999999999", "-1e1000000000000000000"},
    {"-1e400", "-10e399"},
    {"-12345678901234567891", "-12345678901234567891.0"},
    {"-12345678901234567890", "-1234567890123456789e1"},
    {"-10", "-1e1", "-10.0", "-1.0e+1"},
    {"-1.5", "-15e-1", "-1.50"},
    {"-1", "-1.0", "-10e-1", "-0.1e1"},
    {"-0.001", "-1e-3"},
    {"-1e-400"},
    {"0", "-0", "0.0", "-0.00", "0e5", "0.0e-99999999999999999999", "-0e+7"},
    {"1e-999999999999999999999"},
    {"1e-400", "0.1e-399"},
    {"0.1", "1e-1", "0.10", "100e-3"},
    {"0.1000000000000000055511151231257827021181583404541015625"}, // double 0.1
    {"0.3", "3e-1"},
    {"0.30000000000000004"},
    {"1", "1.0", "10e-1", "0.1e1", "1E0", "1.000000000000000000000000000000", "1000000000000000000000000000000e-30"},
    {"1.0000000000000000000000000000000000001"},
    {"9.99"},
    {"10", "1e1", "1.0E+1", "0.01e3"},
    {"99", "9.9e1"},
    {"100", "1e2", "100.0"},
    {"9007199254740992"}, // 2^53: the two next integers are the same double
    {"9007199254740993"},
    {"12345678901234567890", "1.234567890123456789e19"},
    {"12345678901234567891"},
    {"1e400", "10e399"},
    {"1e1000000000000000000", "1e999999999999999999999"} // limit of the exponents
  };
  for(std::size_t i = 0 ; i < groups.size() ; ++i) {
    for(std::size_t j = 0 ; j < groups.size() ; ++j) {
      for(const char* left : groups[i]) {
	for(const char* right : groups[j]) {
	  anch::ut::assertThat((Number(left) <=> Number(right)) == (i <=> j), "Unexpected order of {} and {}", left, right);
	  anch::ut::assertThat((Number(left) == Number(right)) == (i == j), "Unexpected equality of {} and {}", left, right);
	  anch::ut::assertThat((Number(left).hash() == Number(right).hash()) == (i == j), "Unexpected hashes of {} and {}", left, right);
	}
      }
    }
  }
  anch::ut::assertTrue(Number("1.5") > 1 && Number("1.5") < 2 && Number("2.0") == 2 && 3U >= Number("3") && Number("0.1") == 0.1,
		       "Comparison with the numbers of C++");
  for(const auto& [text, integer] : std::initializer_list<std::pair<const char*, bool>>{
      {"0", true}, {"-0.0", true}, {"12", true}, {"1.0", true}, {"1e3", true}, {"10e-1", true}, {"1.50e1", true},
      {"120.0e-1", true}, {"1e999999999999999999999", true}, {"0e-5", true}, {"1.5", false}, {"15e-1", false},
      {"0.1", false}, {"1e-1", false},
      {"1.05e1", false}, {"123.0000000000000000000000000000001", false}, {"1e-999999999999999999999", false}}) {
    anch::ut::assertThat(Number(text).isInteger() == integer, "Unexpected type of {}", text);
  }
}

void
testNumberMultiples() {
  for(const auto& [number, divisor, multiple] : std::initializer_list<std::tuple<const char*, const char*, bool>>{
      {"0.3", "0.1", true}, {"295124.47", "0.01", true}, {"295124.475", "0.01", false}, {"0.3", "0.07", false},
      {"-7.5", "2.5", true}, {"7.5", "-2.5", true}, {"1", "3", false}, {"1.0", "1e0", true}, {"1200", "1.2e3", true},
      {"0", "7", true}, {"-0.00", "0.1", true}, {"0", "0", true}, {"1", "0.0", false}, {"3e21", "3", true},
      {"1e21", "3", false}, {"1e999999", "65536", true}, {"1e15", "65536", false}, {"1e16", "65536", true},
      {"1e-999999", "1e-1000000", true}, {"1e-1000000", "1e-999999", false}, {"5e-324", "1e-324", true},
      {"999999999999999999", "999999999999999999", true}, {"1999999999999999998", "999999999999999999", true},
      {"1999999999999999999", "999999999999999999", false}, {"1000000000000000000", "576460752303423488", false},
      {"1e60", "576460752303423488", true}, {"12345678901234567800", "123456789012345678", true},
      {"0.5", "1234567890123456789012", false}}) {
    anch::ut::assertThat(Number(number).isMultipleOf(Number(divisor)) == std::optional(multiple), "{} / {}: expected {}", number, divisor, multiple);
  }
  anch::ut::assertTrue(!Number("24691357802469135780").isMultipleOf(Number("1234567890123456789")).has_value(), "Divisor of 19 digits");
  // Same results as the integers, with other writings
  for(int number = -60 ; number <= 60 ; ++number) {
    for(int divisor = 1 ; divisor <= 25 ; ++divisor) {
      const bool multiple = number % divisor == 0;
      const bool ten = number * 10 % divisor == 0;
      const std::string digits = std::to_string(number);
      anch::ut::assertThat(Number(digits + "e-3").isMultipleOf(Number(std::to_string(divisor) + "0e-4")) == std::optional(multiple)
			   && Number(digits + ".00").isMultipleOf(Number(divisor)) == std::optional(multiple)
			   && Number(digits + 'e' + "1").isMultipleOf(Number(divisor)) == std::optional(ten),
			   "Unexpected result for {} and {}", number, divisor);
    }
  }
}

void
testNumberConversion() {
  anch::ut::assertTrue(Number("12").to<int>() == 12 && Number("-12").to<int8_t>() == -12 && Number("12").to<double>() == 12.0,
		       "Integer");
  anch::ut::assertTrue(Number("1.0").to<int>() == 1 && Number("-1.20e3").to<int64_t>() == -1200
		       && Number("1500e-2").to<uint16_t>() == 15, "Integers with a decimal point or an exponent");
  anch::ut::assertTrue(Number("-0").to<uint32_t>() == 0U && Number("0.000").to<int>() == 0 && Number("0e99").to<uint8_t>() == 0,
		       "Zero");
  anch::ut::assertTrue(!Number("1.5").to<int>() && !Number("1e-1").to<int>() && !Number("-0.9").to<int>(), "Not an integer");
  anch::ut::assertTrue(Number("127").to<int8_t>() == 127 && !Number("128").to<int8_t>()
		       && Number("-128").to<int8_t>() == -128 && !Number("-129").to<int8_t>()
		       && !Number("-1").to<uint8_t>() && !Number("256").to<uint8_t>(), "Bounds of 8 bits integers");
  using Signed = std::numeric_limits<int64_t>;
  using Unsigned = std::numeric_limits<uint64_t>;
  anch::ut::assertTrue(Number("9223372036854775807").to<int64_t>() == Signed::max()
		       && !Number("9223372036854775808").to<int64_t>()
		       && Number("-9223372036854775808").to<int64_t>() == Signed::min()
		       && Number("1844674407370955161.5e1").to<uint64_t>() == Unsigned::max()
		       && !Number("18446744073709551616").to<uint64_t>() && !Number("1e20").to<uint64_t>()
		       && !Number("1e999999999").to<uint64_t>(), "Bounds of 64 bits integers");
  anch::ut::assertTrue(Number("0.1").to<double>() == 0.1 && Number("0.1").to<float>() == 0.1F
		       && Number("9007199254740993").to<double>() == 9007199254740992.0, "Nearest floating point numbers");
  anch::ut::assertTrue(!Number("1e400").to<double>() && !Number("-1e400").to<double>() && !Number("1e39").to<float>(),
		       "Out of range");
  anch::ut::assertTrue(Number("1e-400").to<double>() == 0.0 && Number("-1e-400").to<double>() == 0.0
		       && Number("1e-60").to<float>() == 0.0F, "Too small");
}

void
testObjectFields() {
  Object object{{"b", 1}, {"a", "x"}, {"c", nullptr}};
  checkWritten(object, R"({"b":1,"a":"x","c":null})");
  checkFields(object);
  object.set("a", true).set("d", Array{1, "2"});
  anch::ut::assertTrue(object.remove("b") && !object.remove("b") && !object.remove("unknown"), "Removed once");
  checkWritten(object, R"({"a":true,"c":null,"d":[1,"2"]})");
  object.find("d")->array()->push_back(3);
  *object.find("c") = "text";
  checkWritten(object, R"({"a":true,"c":"text","d":[1,"2",3]})");
  checkFields(object);
  // A repeated name has its last value at the place of the first one, whatever the number of fields
  for(const int count : {2, 14, 15, 16, 17, 100}) {
    std::string json;
    std::string expected;
    for(int i = 0 ; i < count ; ++i) {
      const std::string name = "\"f" + std::to_string(i) + "\":";
      json += name + "0,";
      expected += (i == 0 ? "{" : ",") + name + (i == 0 ? "\"last\"" : i == 1 ? "[1]" : "0");
    }
    const Value value = anch::json::parse("{" + json + R"("f0":1,"f1":[1],"f0":2,"f0":"last"})");
    checkWritten(value, expected + "}");
    checkFields(*value.object());
  }
  checkWritten(Object{{"a", 1}, {"b", 2}, {"a", 3}}, R"({"a":3,"b":2})");
  // Many fields: added, replaced and removed one by one
  Object many = manyFields(40);
  checkFields(many);
  for(int i = 39 ; i >= 0 ; i -= 2) {
    many.set("f" + std::to_string(i), "replaced");
    anch::ut::assertThat(many.remove("f" + std::to_string(i - 1)), "Field {} is not removed", i - 1);
    many.set("g" + std::to_string(i), i);
    checkFields(many);
  }
  anch::ut::assertThat(many.fields().size() == 40, "{} fields", many.fields().size());
  while(!many.fields().empty()) {
    anch::ut::assertTrue(many.remove(std::string(many.fields()[many.fields().size() / 2].name)), "Removed");
    checkFields(many);
  }
  // Names which are texts of the object itself
  Object own;
  for(int i = 0 ; i < 40 ; ++i) {
    own.set("f" + std::to_string(i), "g" + std::to_string(i));
  }
  for(int i = 0 ; i < 40 ; ++i) {
    own.set(*own.find("f" + std::to_string(i))->text(), i);
    checkFields(own);
  }
  while(!own.fields().empty()) {
    const std::size_t size = own.fields().size();
    anch::ut::assertTrue(own.remove(own.fields().front().name) && own.fields().size() == size - 1, "Removed by its own name");
    checkFields(own);
  }
  // Built at once, or field by field
  std::vector<anch::json::Field> fields;
  for(int i = 0 ; i < 1000 ; ++i) {
    fields.push_back({"f" + std::to_string(i), i});
  }
  const Object built(fields);
  checkFields(built);
  anch::ut::assertTrue(built == manyFields(1000) && built.fields().front().name == "f0" && built.fields().back().name == "f999",
		       "Same object");
}

void
testEquality() {
  const auto equal = [](const char* left, const char* right) {
    const Value a = anch::json::parse(left);
    const Value b = anch::json::parse(right);
    anch::ut::assertThat((a == b) == (b == a), "{} and {}: equality is not symmetric", left, right);
    return a == b;
  };
  for(const auto& [left, right] : std::initializer_list<std::pair<const char*, const char*>>{
      {"null", "null"}, {"1", "1.0"}, {"[1,{\"a\":10e-1}]", "[1.0,{\"a\":1}]"}, {R"({"a":1,"b":2})", R"({"b":2,"a":1})"},
      {"{}", "{}"}, {"[]", "[]"}, {R"("\u00e9")", "\"\xC3\xA9\""}, {R"({"a":1,"a":2})", R"({"a":2})"}}) {
    anch::ut::assertThat(equal(left, right), "{} and {} are equal", left, right);
  }
  for(const auto& [left, right] : std::initializer_list<std::pair<const char*, const char*>>{
      {"null", "false"}, {"0", "false"}, {"0", "\"0\""}, {"1", "true"}, {"[]", "{}"}, {"[]", "null"}, {"[1,2]", "[2,1]"},
      {"[1]", "[1,1]"},
      {R"({"a":1})", R"({"a":2})"}, {R"({"a":1})", R"({"b":1})"}, {R"({"a":1})", R"({"a":1,"b":1})"}, {R"({"a":null})", "{}"},
      {"\"a\"", "\"A\""}, {"12345678901234567890", "12345678901234567891"}}) {
    anch::ut::assertThat(!equal(left, right), "{} and {} are different", left, right);
  }
  Object reversed;
  for(int i = 99 ; i >= 0 ; --i) {
    reversed.set("f" + std::to_string(i), i);
  }
  anch::ut::assertTrue(reversed == manyFields(100), "Order of many fields");
  reversed.set("f50", 51);
  anch::ut::assertTrue(reversed != manyFields(100), "Value of one field");
  anch::ut::assertTrue(Value(1) == 1 && Value("a") == "a" && Value(true) == true && Value(true) != 1 && Value() == nullptr,
		       "Values of C++");
}

void
testModification() {
  Value value = anch::json::parse(R"({"pets":[{"name":"Rex"},{"name":"Tom"}],"count":2})");
  // Independent copy
  Value copy = value;
  copy.resolve("/pets")->array()->push_back(Object{{"name", "Kim"}});
  *copy.resolve("/pets/0/name") = "Max";
  *copy.find("count") = 3;
  copy.object()->set("checked", true);
  checkWritten(copy, R"({"pets":[{"name":"Max"},{"name":"Tom"},{"name":"Kim"}],"count":3,"checked":true})");
  checkWritten(value, R"({"pets":[{"name":"Rex"},{"name":"Tom"}],"count":2})");
  // Copy of an object of many fields
  Value many = manyFields(50);
  const Value manyCopy = many;
  many.object()->remove("f10");
  checkFields(*many.object());
  checkFields(*manyCopy.object());
  anch::ut::assertTrue(manyCopy == manyFields(50) && many != manyCopy, "Copied index");
  // Moved
  const Value moved = std::move(many);
  checkFields(*moved.object());
  // A value replaced by a part of itself, or put in itself
  value = *value.find("pets");
  checkWritten(value, R"([{"name":"Rex"},{"name":"Tom"}])");
  value = std::move(*value.find(1));
  checkWritten(value, R"({"name":"Tom"})");
  value.object()->set("copy", value);
  value.object()->set("name", *value.find("copy"));
  checkWritten(value, R"({"name":{"name":"Tom"},"copy":{"name":"Tom"}})");
  *value.object() = *value.find("copy")->object();
  checkWritten(value, R"({"name":"Tom"})");
  value = Array{value, value};
  checkWritten(value, R"([{"name":"Tom"},{"name":"Tom"}])");
  const Value& same = value;
  value = same;
  checkWritten(value, R"([{"name":"Tom"},{"name":"Tom"}])");
  value = nullptr;
  anch::ut::assertTrue(value.isNull(), "Null");
}

void
testPointer() {
  // Document of RFC 6901 (section 5)
  const Value value = anch::json::parse(
    R"({"foo":["bar","baz"],"":0,"a/b":1,"c%d":2,"e^f":3,"g|h":4,"i\\j":5,"k\"l":6," ":7,"m~n":8})");
  anch::ut::assertTrue(value.resolve("") == &value, "Whole document");
  for(const auto& [pointer, expected] : std::initializer_list<std::pair<const char*, const char*>>{
      {"/foo", R"(["bar","baz"])"}, {"/foo/0", R"("bar")"}, {"/foo/1", R"("baz")"}, {"/", "0"}, {"/a~1b", "1"},
      {"/c%d", "2"}, {"/e^f", "3"}, {"/g|h", "4"}, {"/i\\j", "5"}, {"/k\"l", "6"}, {"/ ", "7"}, {"/m~0n", "8"}}) {
    const Value* const found = value.resolve(pointer);
    anch::ut::assertThat(found != nullptr, "{} is not found", pointer);
    checkWritten(*found, expected);
  }
  for(const char* pointer : {
      "foo", "#/foo", "/unknown", "/foo/2", "/foo/-", "/foo/00", "/foo/01", "/foo/+1", "/foo/-1", "/foo/1.0", "/foo/",
      "/foo/0/", "/foo/0/a", "/a/b", "/foo/18446744073709551616", "/m~n", "/m~", "/m~2n", "/a~01b", "//"}) {
    anch::ut::assertThat(value.resolve(pointer) == nullptr, "{} should not be found", pointer);
  }
  anch::ut::assertTrue(anch::json::parse(R"({"~1":{"":{"":1}}})").resolve("/~01//")->number() != nullptr,
		       "Escaped ~ then 1, and empty names");
}

void
testWrite() {
  const char* const json = R"({"null":null,"empty":[],"none":{},"text":"\"\\/\u0001\ud83d\ude00","list":[[1],[{"a":-0.50}]]})";
  const std::string written = "{\"null\":null,\"empty\":[],\"none\":{},\"text\":\"\\\"\\\\/\\u0001\xF0\x9F\x98\x80\","
    "\"list\":[[1],[{\"a\":-0.50}]]}";
  const Value value = anch::json::parse(json);
  checkWritten(value, written);
  // Every value is written, whatever the options of described objects
  anch::json::MappingOptions options;
  options.serialize_null = false;
  options.serialize_empty_col = false;
  anch::ut::assertTrue(anch::json::serialize(value, options) == written, "Null values and empty arrays and objects");
  options.prettify_nbs = 2;
  const std::string pretty = anch::json::serialize(value, options);
  anch::ut::assertThat(pretty == "{\n  \"null\": null,\n  \"empty\": [],\n  \"none\": {},\n"
		       "  \"text\": \"\\\"\\\\/\\u0001\xF0\x9F\x98\x80\",\n"
		       "  \"list\": [\n    [\n      1\n    ],\n    [\n      {\n        \"a\": -0.50\n      }\n    ]\n  ]\n}",
		       "Unexpected indentation {}", pretty);
  anch::ut::assertTrue(anch::json::parse(pretty, lenient()) == value, "Indented document");
  // Stream, and functions of described objects
  std::ostringstream out;
  anch::json::serialize(value, out);
  anch::ut::assertTrue(out.str() == written, "Stream");
  anch::ut::assertTrue(anch::json::serialize(*value.object()) == written && anch::json::serialize(Array{1, nullptr}) == "[1,null]"
		       && anch::json::serialize(Number("1.0")) == "1.0", "Object, array and number");
  std::istringstream input(written);
  anch::ut::assertTrue(anch::json::parse(input) == value, "Read from a stream");
  // Document of a file
  std::ifstream file("data_set.json");
  const std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  const Value data = anch::json::parse(content, lenient());
  anch::ut::assertTrue(!content.empty() && anch::json::parse(anch::json::serialize(data)) == data, "Written then read again");
}

void
testMapping() {
  const std::string json = R"({"type":"order","data":{"b":[1.0,null],"a":"x"},"previous":null,"labels":{"k":1},)"
    R"("amount":10.00,"items":[1,null,"a"],"byName":{"n":null,"o":{}}})";
  std::istringstream input(json);
  const Event event = anch::json::deserialize<Event>(input);
  anch::ut::assertTrue(event.data.resolve("/b/0")->number()->text() == "1.0" && event.labels.find("k") != nullptr
		       && event.amount.text() == "10.00" && event.items.size() == 3 && event.items[1].isNull()
		       && event.byName.at("n").isNull(), "Fields without description");
  anch::ut::assertTrue(event.previous && event.previous->isNull(), "A null value is present");
  const std::string written = anch::json::serialize(event);
  anch::ut::assertThat(written == json, "Unexpected JSON {}", written);
  // Null and absent values
  std::istringstream absent(R"({"data":null,"amount":null,"labels":null})");
  const Event other = anch::json::deserialize<Event>(absent);
  anch::ut::assertTrue(other.data.isNull() && !other.previous && other.amount == 0 && other.labels.fields().empty(),
		       "Null and absent values");
  const std::string empty = anch::json::serialize(other);
  anch::ut::assertThat(empty == R"({"type":"","data":null,"labels":{},"amount":0,"items":[],"byName":{}})",
		       "Unexpected JSON {}", empty);
  // Errors
  const auto check = [](const char* document, ErrorCode code, std::string_view path) {
    std::istringstream in(document);
    try {
      anch::json::deserialize<Event>(in);
      anch::ut::fail(std::string("Error expected for ") + document);
    } catch(const MappingError& error) {
      anch::ut::assertThat(error.getErrorCode() == code && error.getPath() == path, "Unexpected error {}", error.what());
    }
  };
  check(R"({"type":"order"})", ErrorCode::MISSING_FIELD, "");
  check(R"({"data":{"a":[1,x]}})", ErrorCode::INVALID_FORMAT, "/data/a/1");
  check(R"({"data":1,"labels":[]})", ErrorCode::INVALID_FORMAT, "/labels");
  check(R"({"data":1,"labels":{"k":x}})", ErrorCode::INVALID_FORMAT, "/labels/k");
  check(R"({"data":1,"amount":"1"})", ErrorCode::INVALID_FORMAT, "/amount");
  check(R"({"data":1,"amount":1.})", ErrorCode::INVALID_FORMAT, "/amount");
  check(R"({"data":1,"items":[1,{"a":x}]})", ErrorCode::INVALID_FORMAT, "/items/1/a");
  // Their content is not described: it is not validated
  anch::ut::assertTrue(anch::val::validate(event).empty(), "Validation");
}

void
testLoneSurrogates() {
  const std::string json = R"({"cut \ud83d":["\ud83d","\ude00","\ud83d\ude00"]})";
  checkError(json, {}, ErrorCode::INVALID_FORMAT, "");
  anch::json::MappingOptions options;
  options.deserialize_replace_lone_surrogates = true;
  checkWritten(anch::json::parse(json, options),
	       "{\"cut \xEF\xBF\xBD\":[\"\xEF\xBF\xBD\",\"\xEF\xBF\xBD\",\"\xF0\x9F\x98\x80\"]}");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH JSON value unit tests")
    .description("Test JSON values of any type and structure")
    .add("value-types", testTypes)
    .add("value-invalid", testInvalid)
    .add("value-options", testOptions)
    .add("value-number-text", testNumberText)
    .add("value-number-comparison", testNumberComparison)
    .add("value-number-multiples", testNumberMultiples)
    .add("value-number-conversion", testNumberConversion)
    .add("value-object-fields", testObjectFields)
    .add("value-equality", testEquality)
    .add("value-modification", testModification)
    .add("value-pointer", testPointer)
    .add("value-write", testWrite)
    .add("value-mapping", testMapping)
    .add("value-lone-surrogates", testLoneSurrogates)
    ;
}

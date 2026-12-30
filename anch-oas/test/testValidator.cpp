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
 * Validation of JSON values by the schemas of an API description
 */
#include <algorithm>
#include <cstddef>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include "json/json.hpp"
#include "json/value.hpp"
#include "oas/validator.hpp"
#include "val/regex.hpp"
#include "val/strings.hpp"

#include "ut/assert.hpp"
#include "ut/threadErrors.hpp"
#include "ut/unit.hpp"

using anch::json::Array;
using anch::json::Object;
using anch::json::Value;
using anch::oas::Direction;
using anch::oas::Validation;
using anch::oas::Validator;
using anch::oas::ValidatorOptions;
using anch::oas::Violation;

namespace {

  /*! Types of the schemas which are accepted by a validator */
  template<typename S>
  concept AcceptsSchema = requires(const Validator& validator, S schema, const Value& value) {
    validator.validate(schema, value);
  };

  /*! Read a JSON file, which has spaces and line breaks */
  Value
  readFile(const std::string& path) {
    anch::json::MappingOptions options;
    options.deserialize_max_discard_char = -1;
    std::ifstream input(path);
    return anch::json::parse(input, options);
  }

  /*! Validate a value with a schema which has no reference */
  Validation
  validate(std::string_view schema, const Value& value, ValidatorOptions options = {}) {
    const Validator validator(anch::json::parse(schema), std::move(options));
    return validator.validate(validator.document(), value);
  }

  /*! Paths and keywords of violations */
  std::vector<std::string>
  keywords(const Validation& validation) {
    std::vector<std::string> res;
    std::ranges::transform(validation.violations, std::back_inserter(res), [](const Violation& violation) {
      return violation.path.pointer() + ' ' + violation.keyword;
    });
    return res;
  }

  /*! Paths and messages of violations */
  std::vector<std::string>
  messages(const Validation& validation) {
    std::vector<std::string> res;
    std::ranges::transform(validation.violations, std::back_inserter(res), [](const Violation& violation) {
      return violation.path.pointer() + ": " + violation.message;
    });
    return res;
  }

  /*! Write texts in a message */
  std::string
  join(const std::vector<std::string>& texts) {
    std::string res;
    for(const std::string& text : texts) {
      res += "\n    " + text;
    }
    return res.empty() ? "\n    nothing" : res;
  }

  /*! Repeat a text */
  std::string
  repeat(std::string_view text, std::size_t times) {
    std::string res;
    res.reserve(text.size() * times);
    for(std::size_t i = 0 ; i < times ; ++i) {
      res += text;
    }
    return res;
  }

  /*! Formats of validator-cases.json, whatever the options of anch-val are */
  std::map<std::string, anch::val::FormatValidator, std::less<>>
  formats() {
    const auto matches = [](const char* pattern) {
      return [regex = anch::val::Regex(pattern)](std::string_view text) { return regex.search(text); };
    };
    return {{"date", matches("^\\d{4}-(?:0\\d|1[0-2])-(?:[0-2]\\d|3[01])$")},
	    {"date-time", matches("^\\d{4}-\\d{2}-\\d{2}T\\d{2}:\\d{2}:\\d{2}(?:\\.\\d+)?(?:Z|[+-]\\d{2}:\\d{2})$")},
	    {"email", matches("^[^@\\s]+@[^@\\s]+$")},
	    {"uuid", matches("^[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}$")}};
  }

}

/*! Cases of validator-cases.json: paths and keywords of the violations */
void
testCases() {
  const Value cases = readFile("validator-cases.json");
  ValidatorOptions options;
  options.formats = formats();
  std::string errors;
  for(const anch::json::Field& group : cases.object()->fields()) {
    for(const Value& test : *group.value.array()) {
      const Value* const document = test.find("document");
      const Value* const direction = test.find("direction");
      const Value* const complete = test.find("complete");
      const Validator validator((document != nullptr) ? *document : Value(), options);
      const Validation found = validator.validate(*test.find("schema"), *test.find("value"), (direction == nullptr) ? Direction::UNKNOWN
						  : (*direction->text() == "request") ? Direction::REQUEST : Direction::RESPONSE);
      std::vector<std::string> expected;
      for(const Value& violation : *test.find("violations")->array()) {
	expected.push_back(*violation.find(0)->text() + ' ' + *violation.find(1)->text());
      }
      std::vector<std::string> violations = keywords(found);
      std::ranges::sort(expected);
      std::ranges::sort(violations); // the order is checked by testOrder
      if(violations != expected || found.complete != (complete == nullptr || *complete->boolean())) {
	errors += "\n" + group.name + ", " + *test.find("name")->text() + ": complete " + (found.complete ? "true" : "false")
	  + ", expected" + join(expected) + "\n  found" + join(messages(found));
      }
    }
  }
  anch::ut::assertThat(errors.empty(), "Unexpected results:{}", errors);
}

/*! Messages of the violations */
void
testMessages() {
  const std::initializer_list<std::tuple<const char*, const char*, std::vector<std::string>>> tests = {
    {R"(false)", "1", {": Value is not allowed (false schema)"}},
    {R"({"type":"string"})", "1", {": Type integer is not string"}},
    {R"({"type":["string","null"]})", "1.5", {": Type number is not string or null"}},
    {R"({"type":["1","2","3","4","5","6","7","8","string"]})", "{}", {}},
    {R"({"type":["string","string","string","string","string","string","string","string","string"]})", "[]",
     {": Type array is not string or string or string or string or string or string or string or string or ..."}},
    {R"({"enum":["a",1,null,[1],[],{"a":1},{}]})", R"("b")", {R"(: Value "b" is not allowed (enum: "a", 1, null, [...], [], {...}, {}))"}},
    {R"({"const":4})", "3", {": Value 3 is not const 4"}},
    {R"({"const":"a\"b"})", R"("0123456789012345678901234567890123456789012345678901234567890")",
     {R"(: Value "012345678901234567890123456789012345678901234567890123456..." is not const "a\"b")"}},
    {R"({"const":1})", R"("012345678901234567890123456789012345678901234567890123456789")",
     {R"(: Value "012345678901234567890123456789012345678901234567890123456789" is not const 1)"}},
    {R"({"minLength":3,"maxLength":1})", R"("é1")", {": Length 2 is lower than minLength 3", ": Length 2 is greater than maxLength 1"}},
    {R"({"pattern":"^a$"})", R"("b")", {": Value does not match pattern ^a$"}},
    {R"({"format":"email"})", R"("b")", {": Value is not a valid email (format)"}},
    {R"({"minimum":10,"exclusiveMinimum":10.5})", "5", {": Value 5 is lower than minimum 10", ": Value 5 is lower than or equal to exclusiveMinimum 10.5"}},
    {R"({"maximum":1,"exclusiveMaximum":true})", "1", {": Value 1 is greater than or equal to maximum 1"}},
    {R"({"exclusiveMaximum":1})", "1e2", {": Value 1e2 is greater than or equal to exclusiveMaximum 1"}},
    {R"({"multipleOf":0.07})", "0.3", {": Value 0.3 is not a multiple of 0.07"}},
    {R"({"minItems":2,"maxItems":0})", "[1]", {": Item count 1 is lower than minItems 2", ": Item count 1 is greater than maxItems 0"}},
    {R"({"uniqueItems":true})", "[3,1,2,1.0]", {": Items 1 and 3 are equal (uniqueItems)"}},
    {R"({"contains":{"type":"string"}})", "[1]", {": No item matches contains"}},
    {R"({"contains":{"type":"string"},"minContains":-1})", "[1]", {": No item matches contains"}},
    {R"({"contains":{"type":"string"},"minContains":2,"maxContains":0})", R"([1,"a"])",
     {": Matching item count 1 is lower than minContains 2", ": Matching item count 1 is greater than maxContains 0"}},
    {R"({"contains":{"type":"string"},"maxContains":1})", R"(["b","a"])", {": Matching item count 2 is greater than maxContains 1"}},
    {R"({"required":["a","b"],"minProperties":2,"maxProperties":0})", R"({"a":1})",
     {": Missing required field 'b'", ": Property count 1 is lower than minProperties 2", ": Property count 1 is greater than maxProperties 0"}},
    {R"({"dependentRequired":{"a":["b"]}})", R"({"a":1})", {": Missing field 'b', required with field 'a'"}},
    {R"({"additionalProperties":false})", R"({"a":1})", {"/a: Field is not described (additionalProperties)"}},
    {R"({"unevaluatedProperties":false})", R"({"a":1})", {"/a: Field is not described (unevaluatedProperties)"}},
    {R"({"unevaluatedItems":false})", "[1]", {"/0: Item is not described (unevaluatedItems)"}},
    {R"({"propertyNames":{"maxLength":1}})", R"({"ab":1})", {"/ab: Name is not valid (propertyNames): Length 2 is greater than maxLength 1"}},
    {R"({"anyOf":[{"type":"string"},{"required":["a","b"]},{"properties":{"c":{"type":"string"}}}]})", R"({"c":1})",
     {": Value matches none of the anyOf schemas: /c: Type integer is not string"}},
    {R"({"anyOf":[{"minimum":5,"multipleOf":2},{"minimum":6,"multipleOf":3}]})", "1",
     {": Value matches none of the anyOf schemas: Value 1 is lower than minimum 5"}},
    {R"({"oneOf":[{"type":"string"},{"type":"null"}]})", "1", {": Value matches none of the oneOf schemas: Type integer is not string"}},
    {R"({"items":{"anyOf":[{"minimum":5}]}})", "[1]", {"/0: Value matches none of the anyOf schemas: Value 1 is lower than minimum 5"}},
    {R"({"oneOf":[{"type":"string"},{},{"type":"integer"}]})", "1", {": Value matches the schemas 1 and 2 of oneOf"}},
    {R"({"not":{}})", "1", {": Value matches the schema of not"}},
    {R"({"if":{"pattern":"\\p{L}"},"then":false,"else":false})", R"("a")", {": Value matches neither then nor else"}}
  };
  for(const auto& [schema, value, expected] : tests) {
    const std::vector<std::string> found = messages(validate(schema, anch::json::parse(value)));
    anch::ut::assertThat(found == expected, "{} with {}: expected{}\n  found{}", value, schema, join(expected), join(found));
  }
  // Long texts are cut between two characters
  const std::vector<std::string> pattern = messages(validate("{\"pattern\":\"" + repeat("é", 1000) + "\"}", "a"));
  anch::ut::assertThat(pattern == std::vector<std::string>({": Value does not match pattern " + repeat("é", 248) + "..."}), "Pattern:{}", join(pattern));
  const std::string name = repeat("b", 1000);
  const Validation required = validate("{\"required\":[\"" + name + "\"]}", Object());
  anch::ut::assertThat(messages(required) == std::vector<std::string>({": Missing required field '" + repeat("b", 197) + "...'"}),
		       "Name:{}", join(messages(required)));
  const Validation nested = validate(R"({"anyOf":[{"additionalProperties":{"anyOf":[{"additionalProperties":{"type":"string"}}]}}]})",
				     Object{{name, Object{{name, 1}}}});
  anch::ut::assertThat(nested.violations.size() == 1 && nested.violations[0].message.size() == 1000
		       && nested.violations[0].message.ends_with("Value matches none of the anyOf schemas: /" + repeat("b", 412) + "..."),
		       "Choices:{}", join(messages(nested)));
}

/*! The violations have the order of the values */
void
testOrder() {
  const std::vector<std::string> expected = {" required", "/b type", "/a/0 type", "/a/2 type", "/c additionalProperties", " maxProperties"};
  std::vector<std::string> found = keywords(validate(R"({"required":["z"],"maxProperties":1,"additionalProperties":false,"properties":)"
						     R"({"a":{"items":{"type":"string"}},"b":{"type":"string"}}})",
						     anch::json::parse(R"({"b":1,"a":[1,"x",2],"c":1})")));
  anch::ut::assertThat(found.size() == expected.size() && std::ranges::is_permutation(found, expected), "Violations:{}", join(found));
  std::erase(found, " maxProperties");
  anch::ut::assertThat(std::ranges::equal(found, std::vector(expected.begin(), expected.end() - 1)), "Order:{}", join(found));
}

/*! Document of a validator, copies, schemas which are not in it */
void
testDocument() {
  static_assert(AcceptsSchema<const Value&> && AcceptsSchema<Object> && AcceptsSchema<bool>);
  static_assert(!AcceptsSchema<const char*> && !AcceptsSchema<std::string> && !AcceptsSchema<std::string_view>, "A name is not a schema");
  std::optional<Validator> first(std::in_place, readFile("petstore.json"));
  const Value* const pet = first->document().resolve("/components/schemas/Pet");
  anch::ut::assertTrue(pet != nullptr, "Schema not found");
  const Value value = anch::json::parse(R"({"id":"1"})");
  const std::vector<std::string> expected = messages(first->validate(*pet, value));
  anch::ut::assertThat(!expected.empty(), "The value must be refused");
  const Validator copy = *first;
  first.reset();
  anch::ut::assertThat(copy.document().resolve("/components/schemas/Pet") == pet && messages(copy.validate(*pet, value)) == expected,
		       "The copy has another document");
  // References of a schema which is not in the document
  const Value outside = anch::json::parse(R"({"items":{"$ref":"#/components/schemas/Pet"}})");
  const std::vector<std::string> found = messages(copy.validate(outside, Array{value}));
  anch::ut::assertThat(found.size() == expected.size() && found[0] == "/0" + expected[0], "Schema out of the document:{}", join(found));
}

/*! Formats of anch-val, formats of the caller */
void
testFormats() {
  constexpr std::string_view SCHEMA = R"({"items":{"format":"test-code"},"properties":{"a":{"format":"ipv4"}}})";
  const Value codes = Array{"abc", "ab", 1};
  const Value address = Object{{"a", "256.0.0.1"}};
  constexpr std::string_view OPPOSITE = R"({"not":{"format":"test-code"}})";
  anch::ut::assertThat(validate(SCHEMA, codes).violations.empty(), "Unknown format");
  anch::ut::assertThat(validate(OPPOSITE, "abc").violations.empty() && validate(OPPOSITE, "abc").complete, "Unknown format in not");
  anch::ut::assertThat(keywords(validate(SCHEMA, address)) == std::vector<std::string>({"/a format"}), "Format of anch-val");
  anch::val::registerFormat("test-code", [](std::string_view text) { return text.size() == 3; });
  anch::ut::assertThat(keywords(validate(SCHEMA, codes)) == std::vector<std::string>({"/1 format"}), "Format registered in anch-val");
  anch::ut::assertThat(keywords(validate(OPPOSITE, "abc")) == std::vector<std::string>({" not"}) && validate(OPPOSITE, "ab").violations.empty(),
		       "Format registered in anch-val, in not");
  ValidatorOptions options;
  options.formats.emplace();
  anch::ut::assertThat(validate(SCHEMA, codes, options).violations.empty() && validate(SCHEMA, address, options).violations.empty(), "No format");
  options.formats = {{"test-code", [](std::string_view text) { return text.size() == 2; }}, {"ipv4", nullptr}};
  anch::ut::assertThat(keywords(validate(SCHEMA, codes, options)) == std::vector<std::string>({"/0 format"}), "Format of the caller");
  anch::ut::assertThat(validate(SCHEMA, address, options).violations.empty(), "Format without check");
  anch::val::registerFormat("test-code", nullptr);
}

/*! The same validator is used by several threads, with patterns which are compiled again and again */
void
testThreads() {
  constexpr std::size_t PATTERNS = 40;
  Object properties;
  for(std::size_t i = 0 ; i < PATTERNS ; ++i) {
    properties.set("f" + std::to_string(i), Object{{"$ref", "#/schemas/" + std::to_string(i)}});
  }
  Object schemas;
  for(std::size_t i = 0 ; i < PATTERNS ; ++i) {
    schemas.set(std::to_string(i), Object{{"$anchor", 'a' + std::to_string(i)}, {"pattern", "^a{" + std::to_string(i + 100) + "}$"}});
  }
  schemas.set("all", Object{{"properties", properties}, {"additionalProperties", Object{{"$ref", "#a1"}}}});
  ValidatorOptions options;
  options.max_patterns_memory = 20'000; // less than ten patterns
  options.max_violations = 1000;
  const Value paths = anch::json::parse(R"({"/":{"get":{"responses":{"200":{"content":{"application/json":{"schema":{"$ref":"#/schemas/all"}}}}}}}})");
  const Validator validator(Object{{"paths", paths}, {"schemas", schemas}}, options);
  const Value& schema = *validator.document().resolve("/schemas/all");
  anch::ut::ThreadErrors errors;
  std::vector<std::thread> threads;
  for(std::size_t thread = 0 ; thread < 8 ; ++thread) {
    threads.emplace_back(errors.wrap([&validator, &schema, thread]() {
      const Validator own = validator;
      for(std::size_t i = 0 ; i < 50 ; ++i) {
	Object value;
	for(std::size_t j = 0 ; j < PATTERNS ; ++j) {
	  value.set("f" + std::to_string((j + thread) % PATTERNS), std::string((j + thread) % PATTERNS + ((j == i % PATTERNS) ? 99 : 100), 'a'));
	}
	value.set("other", "a");
	const std::vector<std::string> found = keywords(own.validate(schema, value));
	const std::vector<std::string> expected = {"/f" + std::to_string((i + thread) % PATTERNS) + " pattern", "/other pattern"};
	anch::ut::assertThat(found == expected, "Thread {}, validation {}:{}", thread, i, join(found));
	const std::string body = anch::json::serialize(value);
	const std::size_t differences = own.validateResponse("GET", "/", {.status = 200, .headers = {{"Content-Type", "application/json"}}, .body = body})
	  .differences.size();
	anch::ut::assertThat(differences == expected.size(), "Thread {}, response {}: {} differences", thread, i, differences);
      }
    }));
  }
  for(std::thread& thread : threads) {
    thread.join();
  }
  errors.rethrow();
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("Validator")
    .description("Validation of JSON values by the schemas of an API description")
    .add("cases", testCases)
    .add("messages", testMessages)
    .add("order", testOrder)
    .add("document", testDocument)
    .add("formats", testFormats)
    .add("threads", testThreads);
}

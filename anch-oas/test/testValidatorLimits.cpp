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
 * Limits of a validator: descriptions and values can come from anywhere
 */
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include "json/json.hpp"
#include "json/value.hpp"
#include "oas/validator.hpp"

#include "ut/assert.hpp"
#include "ut/threadErrors.hpp"
#include "ut/unit.hpp"

using anch::json::Array;
using anch::json::Object;
using anch::json::Value;
using anch::oas::Validation;
using anch::oas::Validator;
using anch::oas::ValidatorOptions;

namespace {

  /*! Tree whose nodes have a value and a child */
  constexpr std::string_view TREE = R"({"$ref":"#/Node","Node":{"type":"object","properties":{"v":{"type":"string"},"n":{"$ref":"#/Node"}}}})";

  /*! Validate a value with the root schema of a document */
  Validation
  validate(std::string_view document, const Value& value, const ValidatorOptions& options = {}) {
    const Validator validator(anch::json::parse(document), options);
    return validator.validate(validator.document(), value);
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

  /*! Write a list: texts separated by a comma */
  template<std::invocable<std::string> W>
  std::string
  list(std::size_t size, W&& write) {
    std::string res;
    for(std::size_t i = 0 ; i < size ; ++i) {
      res += (i == 0) ? "" : ",";
      res += std::invoke(write, std::to_string(i));
    }
    return res;
  }

  /*! Tree of several levels, whose nodes have a wrong value from a level */
  Value
  tree(std::size_t levels, std::size_t wrong) {
    Value res = Object();
    for(std::size_t level = levels ; level > 0 ; --level) {
      Object node;
      node.set("v", (level >= wrong) ? Value(1) : Value("a")).set("n", std::move(res));
      res = std::move(node);
    }
    return res;
  }

}

void
testViolations() {
  static constexpr std::string_view SCHEMA = R"({"items":{"type":"string"}})";
  const Value value = Array{1, 2, "a", 3, 4};
  const auto count = [&value](std::size_t max) {
    ValidatorOptions options;
    options.max_violations = max;
    const Validation res = validate(SCHEMA, value, options);
    anch::ut::assertThat(res.complete, "The validation ends with {} violations", max);
    return res.violations.size();
  };
  anch::ut::assertThat(count(20) == 4 && count(4) == 4 && count(3) == 3 && count(1) == 1 && count(0) == 1, "Maximum number of violations");
  anch::ut::assertThat(validate(SCHEMA, Array(100, 1)).violations.size() == 20, "Default maximum number of violations");
  anch::ut::assertThat(validate(R"({"minLength":3,"maxLength":1})", "ab", {.max_violations = 1}).violations.size() == 1, "Two violations at once");
  // The rest of the value is not checked: nothing is missing in the result
  ValidatorOptions options;
  options.max_violations = 1;
  constexpr std::string_view FIELDS = R"({"properties":{"a":{"type":"string"}},"patternProperties":{"\\p{L}":{}},"anyOf":[{"pattern":"\\p{L}"}]})";
  const Validation first = validate(FIELDS, Object{{"a", 1}}, options);
  const Validation all = validate(FIELDS, Object{{"a", 1}});
  anch::ut::assertThat(first.violations.size() == 1 && first.complete, "First violation");
  anch::ut::assertThat(all.violations.size() == 1 && all.complete, "The pattern does not concern the value");
  constexpr std::string_view TEXTS = R"({"properties":{"a":{"type":"string"},"b":{"pattern":"\\p{L}"}}})";
  const Value texts = Object{{"a", 1}, {"b", "x"}};
  anch::ut::assertThat(validate(TEXTS, texts, options).complete && !validate(TEXTS, texts).complete, "Pattern after the last violation");
  // Paths of more than 1 MB
  const Validation names = validate(R"({"additionalProperties":{"items":{"type":"string"}}})", Object{{std::string(600'000, 'a'), Array(10, 1)}});
  anch::ut::assertThat(names.violations.size() == 2 && names.violations[1].path.segments().size() == 2, "Long paths: {}", names.violations.size());
}

void
testDepth() {
  constexpr std::string_view NESTED = R"({"allOf":[{"allOf":[{"type":"string"}]}]})";
  ValidatorOptions options;
  for(options.max_depth = 0 ; options.max_depth <= 4 ; ++options.max_depth) {
    const Validation res = validate(NESTED, 1, options);
    const bool enough = options.max_depth >= 3;
    anch::ut::assertThat(res.complete == enough && res.violations.empty() != enough, "Maximum depth {}", options.max_depth);
  }
  // The schemas which are not applied may describe fields
  options.max_depth = 1;
  const Validation field = validate(R"({"allOf":[{"properties":{"a":{}}}],"unevaluatedProperties":false})", Object{{"a", 1}}, options);
  anch::ut::assertThat(!field.complete && field.violations.empty(), "Fields described by a schema which is not applied");
  options.max_depth = 100;
  const Validation some = validate(TREE, tree(200, 45), options);
  anch::ut::assertThat(!some.complete && !some.violations.empty() && some.violations.size() < 10, "{} violations", some.violations.size());
  anch::ut::assertThat(some.violations[0].path.pointer() == repeat("/n", 44) + "/v", "Path: {}", some.violations[0].path.pointer());
  // Default limit, in a thread
  anch::ut::ThreadErrors errors;
  std::thread thread(errors.wrap([]() {
    const Validation deep = validate(TREE, tree(250, 250));
    anch::ut::assertThat(deep.complete && deep.violations.size() == 1 && deep.violations[0].path.pointer() == repeat("/n", 249) + "/v", "250 levels");
    const Validation deeper = validate(TREE, tree(1000, 1000));
    anch::ut::assertThat(!deeper.complete && deeper.violations.empty(), "1000 levels");
  }));
  thread.join();
  errors.rethrow();
}

void
testSchemas() {
  constexpr std::string_view SCHEMA = R"({"items":{"type":"string"}})";
  Array items(20, "a");
  items[2] = 1;
  ValidatorOptions options;
  options.max_schemas = 21; // the one of the array and the ones of the items
  const Validation all = validate(SCHEMA, items, options);
  anch::ut::assertThat(all.complete && all.violations.size() == 1, "All the schemas are applied");
  options.max_schemas = 20;
  const Validation stopped = validate(SCHEMA, items, options);
  anch::ut::assertThat(!stopped.complete && stopped.violations.size() == 1, "The violations found before the limit are kept");
  // A choice which refuses the value has a violation, even when there are no more schemas for its explanation
  constexpr std::string_view CHOICE = R"({"anyOf":[{"type":"string"},{"minimum":5}]})";
  for(const auto& [max, message] : std::initializer_list<std::pair<std::size_t, const char*>>{
      {3, "Value matches none of the anyOf schemas"},
      {4, "Value matches none of the anyOf schemas: Type integer is not string"},
      {5, "Value matches none of the anyOf schemas: Value 1 is lower than minimum 5"}}) {
    const Validation choice = validate(CHOICE, 1, {.max_schemas = max});
    anch::ut::assertThat(choice.complete && choice.violations.size() == 1 && choice.violations[0].message == message, "{} schemas", max);
  }
  // Choices which refer to themselves: 2^40 schemas
  const Validation choices = validate(R"({"$ref":"#/A","A":{"type":"object","anyOf":[{"properties":{"n":{"$ref":"#/A"}}},{"properties":{"n":{"$ref":"#/A"}}}]}})",
				      anch::json::parse(repeat("{\"n\":", 40) + '1' + repeat("}", 40)), {.max_schemas = 100'000});
  anch::ut::assertThat(!choices.complete, "Choices inside one another");
  // Memory: the choices and the schemas which have unevaluatedItems remember the items which are described
  const Array zeros(300'000, 0);
  for(const std::string_view schema : {R"({"unevaluatedItems":true,"anyOf":[)", R"({"unevaluatedItems":true,"allOf":[)"}) {
    const std::string document = std::string(schema) + repeat(schema, 250) + "{}" + repeat("]}", 251);
    anch::ut::assertThat(!validate(document, zeros, {.max_duration = std::chrono::hours(1)}).complete, "250 schemas {}", schema);
  }
}

void
testDuration() {
  const auto now = []() { return std::chrono::steady_clock::now(); };
  constexpr std::string_view SCHEMA = R"({"items":{"type":"string"}})";
  const Array items(100'000, "a");
  const auto start = now();
  const Validation stopped = validate(SCHEMA, items, {.max_duration = std::chrono::milliseconds(1)});
  anch::ut::assertThat(!stopped.complete && stopped.violations.empty() && now() - start >= std::chrono::milliseconds(1), "Maximum duration");
  for(const std::chrono::milliseconds duration : {std::chrono::milliseconds(0), std::chrono::milliseconds(-1), std::chrono::milliseconds::min()}) {
    ValidatorOptions options;
    options.max_duration = duration;
    anch::ut::assertThat(!validate(SCHEMA, items, options).complete, "Duration of {} ms", duration.count());
    anch::ut::assertThat(validate(SCHEMA, Array{"a"}, options).complete, "Short validation, duration of {} ms", duration.count());
  }
  anch::ut::assertThat(validate(SCHEMA, items, {.max_duration = std::chrono::milliseconds::max()}).complete, "Unlimited duration");
}

void
testPatterns() {
  // Patterns which are compiled again when they are needed, or which are never kept
  constexpr std::string_view SCHEMA = R"({"items":{"anyOf":[{"pattern":"^a{1000}$"},{"pattern":"^b{1000}$"},{"pattern":"^c$"}]}})";
  const Value values = Array{std::string(1000, 'a'), std::string(1000, 'b'), "c", std::string(999, 'a')};
  for(const std::size_t memory : {std::size_t{0}, std::size_t{1000}, std::size_t{20'000}, std::size_t{1'000'000}}) {
    ValidatorOptions options;
    options.max_patterns_memory = memory;
    const Validator validator(anch::json::parse(SCHEMA), options);
    for(std::size_t i = 0 ; i < 3 ; ++i) {
      const Validation res = validator.validate(validator.document(), values);
      anch::ut::assertThat(res.complete && res.violations.size() == 1 && res.violations[0].path.pointer() == "/3", "Memory of {} bytes", memory);
    }
  }
}

/*! Descriptions and values whose validation would last for minutes */
void
testHostile() {
  const auto many = [](const std::string& schema) { // schema applied 5000 times
    return "{\"A\":" + schema + ",\"allOf\":[" + repeat("{\"$ref\":\"#/A\"},", 5000) + "{}]}";
  };
  const auto fields = [](std::size_t size) { return '{' + list(size, [](const std::string& i) { return '"' + i + "\":0"; }) + '}'; };
  const std::string zeros = repeat("0,", 10'000);
  const std::vector<std::tuple<std::string, std::string, std::string>> tests = {
    {"values of enum", many("{\"enum\":[" + list(20'000, std::identity()) + "]}"), "-1"},
    {"arrays of enum", many("{\"enum\":[" + list(10, [&zeros](const std::string& i) { return '[' + zeros + i + ']'; }) + "]}"), '[' + zeros + "-1]"},
    {"const", many("{\"const\":" + fields(10'000) + '}'), fields(9'999).insert(1, "\"x\":0,")},
    {"unknown keywords", many(fields(50'000)), "1"},
    {"names of required", many("{\"required\":[" + repeat("\"a\",", 20'000) + "\"a\"]}"), "{\"a\":1}"},
    {"names of dependentRequired",
     many("{\"dependentRequired\":{" + list(20'000, [](const std::string& i) { return "\"x" + i + "\":[]"; }) + "}}"), "{\"a\":1}"},
    {"names of type", many("{\"type\":[" + repeat("\"array\",", 50'000) + "\"integer\"]}"), "1"},
    {"long number", many(R"({"minimum":0,"multipleOf":3})"), '3' + std::string(1'000'000, '0')},
    {"long text", many(R"({"allOf":[{"minLength":1},{"minLength":1},{"minLength":1}]})"), '"' + std::string(1'000'000, 'a') + '"'},
    {"patterns", "{\"allOf\":[" + list(20'000, [](const std::string& i) { return "{\"pattern\":\"^(?:b{1000}){45}c" + i + "|a\"}"; }) + "]}", "\"a\""},
    {"slow pattern", R"({"pattern":"(a?){10000}b"})", '"' + std::string(100'000, 'a') + '"'},
    {"patternProperties", "{\"patternProperties\":{" + list(1000, [](const std::string& i) { return "\"^x" + i + "$\":{}"; }) + "}}", fields(20'000)},
    {"uniqueItems at each level", R"({"$ref":"#/A","A":{"uniqueItems":true,"items":{"$ref":"#/A"}}})",
     repeat("[0,", 400) + '[' + repeat("0,", 100'000) + "1]" + repeat("]", 400)},
    {"choices inside one another", R"({"$ref":"#/A","A":{"type":"object","anyOf":[{"additionalProperties":{"$ref":"#/A"}},{"additionalProperties":{"$ref":"#/A"}}]}})",
     repeat("{\"a\":", 60) + '1' + repeat("}", 60)},
    {"long names in the messages", R"({"$ref":"#/A","A":{"anyOf":[{"type":"object","additionalProperties":{"$ref":"#/A"}}]}})",
     repeat("{\"" + std::string(100'000, 'a') + "\":", 60) + '1' + repeat("}", 60)},
    {"fields which are not sent", "{\"allOf\":[" + list(2000, [](const std::string& i) { return "{\"properties\":{\"" + i + "\":{\"readOnly\":true}}}"; }) + "],\"required\":["
     + list(20'000, [](const std::string& i) { return '"' + i.substr(0, 3) + '"'; }) + "]}", "{}"}
  };
  for(const auto& [name, document, value] : tests) {
    const Validator validator(anch::json::parse(document), {.max_violations = 1'000'000, .max_duration = std::chrono::milliseconds(20)});
    const Value json = anch::json::parse(value);
    const auto start = std::chrono::steady_clock::now();
    const Validation res = validator.validate(validator.document(), json, anch::oas::Direction::REQUEST);
    const auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
    anch::ut::assertThat(!res.complete && duration < std::chrono::seconds(2), "{}: {} ms, {} violations", name, duration.count(), res.violations.size());
  }
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("Validator: limits")
    .description("Limits of the validation of JSON values by the schemas of an API description")
    .add("violations", testViolations)
    .add("depth", testDepth)
    .add("schemas", testSchemas)
    .add("duration", testDuration)
    .add("patterns", testPatterns)
    .add("hostile", testHostile);
}

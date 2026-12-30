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
 * Comparison of HTTP responses with the description of their endpoint
 */
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <fstream>
#include <functional>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "json/json.hpp"
#include "json/value.hpp"
#include "oas/validator.hpp"

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::json::Array;
using anch::json::Object;
using anch::json::Value;
using anch::oas::Difference;
using anch::oas::HttpResponse;
using anch::oas::ResponseValidation;
using anch::oas::Validator;
using anch::oas::ValidatorOptions;

namespace {

  /*! Name of a kind in response-cases.json */
  std::string
  nameOf(Difference::Kind kind) {
    using enum Difference::Kind;
    switch(kind) {
    case ENDPOINT: return "ENDPOINT";
    case STATUS: return "STATUS";
    case HEADER: return "HEADER";
    case MEDIA_TYPE: return "MEDIA_TYPE";
    case BODY: return "BODY";
    case JSON: return "JSON";
    case SCHEMA: return "SCHEMA";
    }
    return "unknown";
  }

  /*! Kind and values of a difference, as in response-cases.json */
  std::string
  write(const Difference& difference) {
    using enum Difference::Kind;
    Array res = {nameOf(difference.kind)};
    if(difference.kind == HEADER || difference.kind == MEDIA_TYPE) {
      res.push_back(difference.name);
    } else if(difference.kind == SCHEMA) {
      res.push_back(difference.path.pointer());
      res.push_back(difference.keyword);
    }
    std::ranges::copy(difference.described, std::back_inserter(res));
    return anch::json::serialize(res);
  }

  /*! Texts of the differences, one by line */
  std::string
  write(const ResponseValidation& result, const std::function<std::string(const Difference&)>& text) {
    std::string res = "status " + result.status.value_or("none") + (result.complete ? "" : ", not complete");
    for(const Difference& difference : result.differences) {
      res += "\n    " + text(difference);
    }
    return res;
  }

  std::string
  kinds(const ResponseValidation& result) {
    return write(result, [](const Difference& difference) { return write(difference); });
  }

  std::string
  messages(const ResponseValidation& result) {
    return write(result, [](const Difference& difference) { return nameOf(difference.kind) + ": " + difference.message; });
  }

  /*! Compare a response with the operation GET / whose responses are given */
  ResponseValidation
  compare(Value responses, const HttpResponse& response, ValidatorOptions options = {}) {
    const Object document = {{"paths", Object{{"/", Object{{"get", Object{{"responses", std::move(responses)}}}}}}}};
    return Validator(document, std::move(options)).validateResponse("GET", "/", response);
  }

  /*! Description of a JSON body, for the status 200 */
  Value
  described(std::string_view schema) {
    return Object{{"200", Object{{"content", Object{{"application/json", Object{{"schema", anch::json::parse(schema)}}}}}}}};
  }

  /*! JSON response */
  HttpResponse
  json(std::string_view body) {
    return {.status = 200, .headers = {{"Content-Type", "application/json"}}, .body = body};
  }

  void
  assertResult(const std::string& found, const std::string& expected) {
    anch::ut::assertThat(found == expected, "Unexpected result: {}\nexpected: {}", found, expected);
  }

}

/*! Cases of response-cases.json */
void
testCases() {
  std::ifstream input("response-cases.json");
  anch::json::MappingOptions options;
  options.deserialize_max_discard_char = -1;
  const Value file = anch::json::parse(input, options);
  std::string errors;
  for(const Value& test : *file.find("cases")->array()) {
    HttpResponse response = {.status = *test.find("status")->number()->to<int>()};
    if(const Value* const headers = test.find("headers")) {
      for(const anch::json::Field& header : headers->object()->fields()) {
	response.headers.emplace_back(header.name, *header.value.text());
      }
    }
    if(const Value* const body = test.find("body")) {
      response.body = *body->text();
    }
    const Value* const status = test.find("response");
    std::string expected = "status " + ((status != nullptr) ? *status->text() : "none")
      + (test.find("complete") == nullptr ? "" : ", not complete");
    for(const Value& difference : *test.find("differences")->array()) {
      expected += "\n    " + anch::json::serialize(difference);
    }
    const Validator validator(*file.find("documents")->find(*test.find("document")->text()));
    const ResponseValidation result = validator.validateResponse(*test.find("method")->text(), *test.find("path")->text(), response);
    if(const std::string found = kinds(result) ; found != expected) {
      errors += "\n" + *test.find("name")->text() + ": " + messages(result) + "\n  expected " + expected + "\n  found " + found;
    }
  }
  anch::ut::assertThat(errors.empty(), "Unexpected results:{}", errors);
}

/*! Messages of the differences */
void
testMessages() {
  const Validator validator(Object{{"paths", Object{{"/pets/{id}", Object{{"get", Object{{"responses", Object{
    {"200", Object{{"headers", Object{{"X-Total", Object{{"required", true}}}}},
		   {"content", Object{{"application/json", Object{{"schema", Object{{"required", Array{"name"}}}}}}, {"text/*", Object()}}}}},
    {"default", Object{{"description", "Error"}}}}}}}, {"put", Object()}}}}}});
  assertResult(messages(validator.validateResponse("DELETE", "/pets/{id}", {.status = 200})),
	       "status none\n    ENDPOINT: Endpoint DELETE /pets/{id} is not described");
  assertResult(messages(validator.validateResponse("PUT", "/pets/{id}", {.status = 200})),
	       "status none\n    STATUS: Status 200 is not described (described: none)");
  assertResult(messages(compare(Object{{"200", Value()}, {"4XX", Value()}}, {.status = 500})),
	       "status none\n    STATUS: Status 500 is not described (described: 200, 4XX)");
  assertResult(messages(validator.validateResponse("GET", "/pets/{id}", {.status = 500, .body = "error"})),
	       "status default\n    BODY: Body is not described for the status default");
  assertResult(messages(validator.validateResponse("GET", "/pets/{id}", {.status = 200, .body = "a"})),
	       "status 200\n    HEADER: Missing required header 'X-Total'\n"
	       "    MEDIA_TYPE: Missing header 'Content-Type' (described: application/json, text/*)");
  HttpResponse response = {.status = 200, .headers = {{"x-total", "1"}, {"CONTENT-TYPE", "Image/PNG"}}, .body = "a"};
  assertResult(messages(validator.validateResponse("GET", "/pets/{id}", response)),
	       "status 200\n    MEDIA_TYPE: Media type Image/PNG is not described (described: application/json, text/*)");
  response = {.status = 200, .headers = {{"X-Total", "1"}, {"Content-Type", "application/json"}}, .body = "{}"};
  assertResult(messages(validator.validateResponse("GET", "/pets/{id}", response)),
	       "status 200\n    SCHEMA: Missing required field 'name'");
  assertResult(messages(compare(described("{}"), json("[1,]"))),
	       "status 200\n    JSON: Body is not a JSON document: /1: Unexpected character ']' found at 3 near '[1,]'");
}

/*! Names of the response */
void
testNames() {
  // The first header is used when there are several ones
  const Value responses = Object{{"200", Object{{"content", Object{{"text/plain", Object()}}}}}};
  HttpResponse response = {.status = 200, .headers = {{"Content-Type", "text/plain"}, {"Content-Type", "text/html"}}, .body = "a"};
  assertResult(kinds(compare(responses, response)), "status 200");
  std::ranges::reverse(response.headers);
  assertResult(kinds(compare(responses, response)), "status 200\n    [\"MEDIA_TYPE\",\"text/html\",\"text/plain\"]");
  // The texts are UTF-8, whatever the server sends
  assertResult(kinds(compare(responses, {.status = 200, .headers = {{"Content-Type", "caf\xE9/json; charset=\xE9"}}, .body = "a"})),
	       "status 200\n    [\"MEDIA_TYPE\",\"caf\uFFFD/json\",\"text/plain\"]");
  // Long names are cut, but not in the middle of a character
  const std::string name = "a" + std::string(300, 'b');
  ResponseValidation result = compare(Object{{"200", Object{{"headers", Object{{name, Object{{"required", true}}}}}}}}, {.status = 200});
  assertResult(result.differences.at(0).name, name.substr(0, 197) + "...");
  assertResult(result.differences.at(0).message, "Missing required header '" + name.substr(0, 57) + "...'");
  result = compare(responses, {.status = 200, .headers = {{"Content-Type", name}}, .body = "a"});
  assertResult(result.differences.at(0).name, name.substr(0, 197) + "...");
  std::string accents;
  for(int i = 0 ; i < 200 ; ++i) {
    accents += "é";
  }
  result = compare(Object{{accents, Object()}}, {.status = 200});
  assertResult(result.differences.at(0).described.at(0), accents.substr(0, 196) + "...");
  // The first names are enough
  Object many;
  for(int i = 1000 ; i < 2000 ; ++i) {
    many.set(std::to_string(i), Object());
  }
  result = compare(many, {.status = 200});
  anch::ut::assertThat(result.differences.at(0).described.size() == 100, "{} names", result.differences.at(0).described.size());
  assertResult(result.differences.at(0).message,
	       "Status 200 is not described (described: 1000, 1001, 1002, 1003, 1004, 1005, 1006, 1007, ...)");
}

/*! Limits of the options */
void
testLimits() {
  Object headers;
  for(int i = 0 ; i < 30 ; ++i) {
    headers.set("X-" + std::to_string(i), Object{{"required", true}});
  }
  Value responses = described(R"({"items":{"type":"string"}})");
  responses.find("200")->object()->set("headers", headers);
  std::string body = "[0";
  for(int i = 1 ; i < 30 ; ++i) {
    body += "," + std::to_string(i);
  }
  body += ']';
  const auto count = [&responses, &body](std::size_t max) {
    ValidatorOptions options;
    options.max_violations = max;
    const ResponseValidation result = compare(responses, json(body), options);
    anch::ut::assertTrue(result.complete, "The result is complete");
    const auto missing = static_cast<std::size_t>(std::ranges::count(result.differences, Difference::Kind::HEADER, &Difference::kind));
    return std::pair(missing, result.differences.size() - missing);
  };
  anch::ut::assertTrue(count(20) == std::pair<std::size_t, std::size_t>(20, 20), "20 missing headers and 20 violations");
  anch::ut::assertTrue(count(0) == std::pair<std::size_t, std::size_t>(1, 1), "At least one missing header and one violation");
  anch::ut::assertTrue(count(100) == std::pair<std::size_t, std::size_t>(30, 30), "All the missing headers and violations");
  // Size of the body
  ValidatorOptions options;
  options.max_body_size = body.size();
  anch::ut::assertTrue(compare(responses, json(body), options).complete, "Body which has the maximum size");
  options.max_body_size = body.size() - 1;
  ResponseValidation result = compare(described("false"), json(body), options);
  assertResult(kinds(result), "status 200, not complete");
  // Levels of the body: it is JSON, whatever their number is
  const std::string levels = std::string(100, '[') + std::string(100, ']');
  options = {};
  options.max_depth = 100;
  assertResult(kinds(compare(described("{}"), json(levels), options)), "status 200");
  options.max_depth = 99;
  assertResult(kinds(compare(described("{}"), json(levels), options)), "status 200, not complete");
  options.max_depth = 0; // not the one of the reader, which means that there is no limit
  assertResult(kinds(compare(described("{}"), json("[]"), options)), "status 200, not complete");
  assertResult(kinds(compare(described("{}"), json(std::string(1'000'000, '[')), options)), "status 200, not complete");
  // The options of the application are not used to read the body
  responses = described("{}");
  anch::json::DEFAULT_MAPPING_OPTIONS.max_payload = 1;
  assertResult(kinds(compare(responses, json(" [1] "))), "status 200");
  anch::json::DEFAULT_MAPPING_OPTIONS = {};
}

/*! Documents and responses made to be slow */
void
testHostile() {
  using std::chrono::steady_clock;
  constexpr std::size_t LARGE = 20'000;
  constexpr std::chrono::milliseconds NO_LIMIT = std::chrono::hours(1);
  constexpr std::chrono::milliseconds LIMIT(10); // too short for the cases which use it, whatever the speed is
  ValidatorOptions options;
  const auto run = [&options, NO_LIMIT](std::string_view name, const Value& document, const HttpResponse& response,
					std::chrono::milliseconds limit) {
    options.max_duration = limit;
    const Validator validator(document, options);
    const steady_clock::time_point start = steady_clock::now();
    const ResponseValidation result = validator.validateResponse("GET", "/", response);
    const auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(steady_clock::now() - start);
    anch::ut::assertThat(result.complete == (limit == NO_LIMIT) && duration < std::chrono::seconds(5),
			 "{}: complete {}, {} differences in {}", name, result.complete, result.differences.size(), duration);
  };
  const auto document = [](Value responses, Object components) {
    return Object{{"paths", Object{{"/", Object{{"get", Object{{"responses", std::move(responses)}}}}}}}, {"components", std::move(components)}};
  };
  // Each header follows a loop of long references
  const std::string name(10'000, 'a');
  std::vector<anch::json::Field> fields;
  for(std::size_t i = 0 ; i < LARGE ; ++i) {
    fields.push_back({.name = std::to_string(i), .value = Object{{"$ref", "#/components/loop"}}});
  }
  run("references", document(Object{{"200", Object{{"headers", Object(fields)}}}},
			     {{"loop", Object{{"$ref", "#/components/" + name}}}, {name, Object{{"$ref", "#/components/" + name}}}}),
      {.status = 200}, LIMIT);
  // Each required header is searched among a lot of headers
  for(std::size_t i = 0 ; i < LARGE ; ++i) {
    fields[i].value = Object{{"required", true}};
  }
  HttpResponse response = {.status = 200, .headers = std::vector<std::pair<std::string_view, std::string_view>>(10'000, {"X-Same", "1"})};
  response.headers.emplace_back("0", "1");
  run("required headers", document(Object{{"200", Object{{"headers", Object(fields)}}}}, {}), response, NO_LIMIT); // 20 missing ones
  for(std::size_t i = 0 ; i < LARGE ; ++i) {
    fields[i] = {.name = "x" + std::to_string(i), .value = Object{{"required", true}}};
  }
  options.max_violations = LARGE;
  run("missing headers", document(Object{{"200", Object{{"headers", Object(fields)}}}}, {}), response, LIMIT);
  options.max_violations = 20;
  // Statuses and media types which are listed
  run("statuses", document(Object(fields), {}), {.status = 200}, NO_LIMIT);
  for(std::size_t i = 0 ; i < LARGE ; ++i) {
    fields[i].name = "a/" + std::to_string(i);
  }
  run("media types", document(Object{{"200", Object{{"content", Object(fields)}}}}, {}), json("1"), NO_LIMIT);
  // The time of the reading of the body counts
  std::string body = "[1";
  for(std::size_t i = 0 ; i < LARGE ; ++i) {
    body += ",1";
  }
  body += ']';
  run("large body", document(described(R"({"items":{"type":"integer"}})"), {}), json(body), std::chrono::milliseconds(0));
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("anch-oas-validator-responses")
    .description("Comparison of HTTP responses with an API description")
    .add("cases", testCases)
    .add("messages", testMessages)
    .add("names", testNames)
    .add("limits", testLimits)
    .add("hostile", testHostile);
}

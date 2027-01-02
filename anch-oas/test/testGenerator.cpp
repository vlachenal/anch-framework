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
#include <algorithm>
#include <functional>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

#include "json/mappingError.hpp"
#include "oas/modelGenerator.hpp"
#include "oas/spec.hpp"

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::oas::GeneratedModels;
using anch::oas::GeneratorError;
using anch::oas::ModelOptions;


/*!
 * OpenAPI document with schemas
 */
std::string
spec(const std::string& schemas) {
  return R"({"openapi":"3.0.3","info":{"title":"Test","version":"1"},"components":{"schemas":)" + schemas + "}}";
}

/*!
 * Generate models from document
 */
GeneratedModels
generate(const std::string& document, const ModelOptions& options = ModelOptions()) {
  std::istringstream input(document);
  GeneratedModels models = anch::oas::generateModels(anch::oas::parse(input), options);
  for(const std::string& warning : models.warnings) {
    std::cout << "warning: " << warning << std::endl;
  }
  return models;
}

/*!
 * Check that function raises exception with message which contains text
 */
template<typename E>
void
checkError(std::function<void()> func, const std::string& expected) {
  try {
    func();
    anch::ut::fail("Error expected: " + expected);
  } catch(const E& error) {
    std::string message = error.what();
    std::cout << "Error: " << message << std::endl;
    anch::ut::assertThat(message.find(expected) != std::string::npos, "'{}' expected in '{}'", expected, message);
  }
}

void
contains(const std::string& text, const std::string& expected) {
  anch::ut::assertThat(text.find(expected) != std::string::npos, "'{}' not found in:\n{}", expected, text);
}

void
testVersion() {
  checkError<std::invalid_argument>([]() { generate(R"({"openapi":"3.1.0","info":{"title":"t","version":"1"}})"); }, "Unsupported OpenAPI version 3.1.0");
  checkError<std::invalid_argument>([]() { generate(R"({"swagger":"2.0","info":{"title":"t","version":"1"}})"); }, "Swagger 2.0");
  GeneratedModels models = generate(R"({"openapi":"3.0.0","info":{"title":"t","version":"1"}})");
  contains(models.header, "namespace model {");
}

void
testInvalidJson() {
  checkError<anch::json::MappingError>([]() { generate(R"({"openapi":"3.0.0","components":{"schemas":{"A":{"type":}}}})"); }, "");
}

#ifdef ANCH_OAS_TEST_NO_YAML
void
testYamlNotBuilt() {
  checkError<std::invalid_argument>([]() { generate("openapi: 3.0.3\n"); }, "ANCH_BUILD_YAML");
}
#endif

void
testUnknownReference() {
  checkError<GeneratorError>([]() {
    generate(spec(R"({"Pet":{"type":"object","properties":{"x":{"$ref":"#/components/schemas/Missing"}}}})"));
  }, "Pet.x: Unknown reference '#/components/schemas/Missing'");
}

void
testExternalReference() {
  GeneratedModels models = generate(spec(R"({"Pet":{"type":"object","properties":{"x":{"$ref":"other.json#/components/schemas/X"}}}})"));
  anch::ut::assertThat(models.warnings.size() == 1, "1 warning expected ; found {}", models.warnings.size());
  contains(models.warnings[0], "Pet.x: reference 'other.json#/components/schemas/X'");
  contains(models.header, "// Not generated: x: reference");
}

void
testStrict() {
  ModelOptions options;
  options.strict = true;
  checkError<GeneratorError>([&]() {
    generate(spec(R"({"Pet":{"type":"object","properties":{"p":{"oneOf":[{"type":"string"},{"type":"integer"}]}}}})"), options);
  }, "Pet.p: oneOf / anyOf");
}

void
testOptions() {
  for(const char* ns : {"", "a::", "::a", "a:b", "a::1b", "class", "a-b"}) {
    ModelOptions options;
    options.ns = ns;
    checkError<GeneratorError>([&]() { generate(spec("{}"), options); }, "Invalid namespace");
  }
  for(const char* name : {"", "a/b", "a\\b"}) {
    ModelOptions options;
    options.name = name;
    checkError<GeneratorError>([&]() { generate(spec("{}"), options); }, "Invalid file name");
  }
  ModelOptions options;
  options.ns = "my_api::v1::model";
  options.name = "api";
  GeneratedModels models = generate(spec(R"({"A":{"type":"object","properties":{"a":{"type":"string"}}}})"), options);
  contains(models.header, "namespace my_api::v1::model {");
  contains(models.source, "#include \"api.hpp\"");
  contains(models.header, "anch::ObjectMapper<::my_api::v1::model::A> auto& mapper");
}

void
testMemberNames() {
  GeneratedModels models = generate(spec(R"({"A":{"type":"object","required":["class"],"properties":{
    "class":{"type":"string"},"first-name":{"type":"string"},"first_name":{"type":"string"},"$id":{"type":"string"},
    "2fa":{"type":"boolean"},"_Links":{"type":"string"},"NULL":{"type":"string"},"errno":{"type":"string"},"B":{"type":"string"}}},
    "B":{"type":"object","properties":{"a":{"type":"string"}}}})"));
  contains(models.header, "std::string class_;");
  contains(models.header, "std::optional<std::string> first_name;");
  contains(models.header, "std::optional<std::string> first_name_;");
  contains(models.header, "std::optional<std::string> _id;");
  contains(models.header, "std::optional<bool> _2fa;");
  contains(models.header, "std::optional<std::string> m_Links;");
  contains(models.header, "std::optional<std::string> NULL_;");
  contains(models.header, "std::optional<std::string> errno_;");
  contains(models.header, "std::optional<std::string> B_;");
  contains(models.header, ".registerField(\"class\", &::model::A::class_, anch::val::required)");
  contains(models.header, ".registerField(\"$id\", &::model::A::_id)");
}

void
testTypeNames() {
  GeneratedModels models = generate(spec(R"({"pet-store":{"type":"object","properties":{"a":{"type":"string"}}},
    "pet_store":{"type":"object","properties":{"a":{"type":"string"}}},"2fa":{"type":"string"},"my.status":{"type":"string","enum":["a"]}})"));
  contains(models.header, "struct PetStore {");
  contains(models.header, "struct PetStore2 {");
  contains(models.header, "using M2fa = std::string;");
  contains(models.header, "enum class MyStatus {");
}

void
testEnumValues() {
  GeneratedModels models = generate(spec(R"({"E":{"type":"string","enum":["in-stock","inStock","","null","a\"b\\c","2x","in-stock",null]}})"));
  contains(models.header, "IN_STOCK, ");
  contains(models.header, "IN_STOCK_2, ");
  contains(models.header, "EMPTY, ");
  contains(models.header, "NULL_, ");
  contains(models.header, "A_B_C, ");
  contains(models.header, "_2X ");
  contains(models.header, "anch::ScalarValue<::model::E>{::model::E::A_B_C, \"a\\\"b\\\\c\"}");
  anch::ut::assertThat(models.header.find("{::model::E::IN_STOCK_2, \"in-stock\"}") == std::string::npos, "Duplicated value should be ignored");
}

void
testRecursiveAlias() {
  GeneratedModels models = generate(spec(R"({"A":{"type":"array","items":{"$ref":"#/components/schemas/A"}}})"));
  anch::ut::assertThat(models.warnings.size() == 1, "1 warning expected ; found {}", models.warnings.size());
  contains(models.warnings[0], "recursive reference '#/components/schemas/A'");
}

void
testInheritedWarnings() {
  GeneratedModels models = generate(spec(R"({"A":{"type":"object","properties":{"any":{}}},
    "B":{"allOf":[{"$ref":"#/components/schemas/A"}]},"C":{"allOf":[{"$ref":"#/components/schemas/B"}]}})"));
  anch::ut::assertThat(models.warnings.size() == 1, "1 warning expected ; found {}", models.warnings.size());
  contains(models.warnings[0], "A.any: schema without type");
}

void
testRecursiveAllOf() {
  GeneratedModels models = generate(spec(R"({"A":{"allOf":[{"$ref":"#/components/schemas/B"}]},"B":{"allOf":[{"$ref":"#/components/schemas/A"}]}})"));
  anch::ut::assertThat(models.warnings.size() == 2, "2 warnings expected ; found {}", models.warnings.size());
  contains(models.warnings[0], "recursive allOf composition");
}

void
testNoUuid() {
  std::string document = spec(R"({"A":{"type":"object","properties":{"id":{"type":"string","format":"uuid"}}}})");
  GeneratedModels models = generate(document);
  contains(models.header, "#include \"uuid.hpp\"");
  contains(models.header, "std::optional<anch::UUID> id;");
  ModelOptions options;
  options.uuid = false;
  models = generate(document, options);
  anch::ut::assertThat(models.header.find("uuid.hpp") == std::string::npos, "uuid.hpp should not be included");
  contains(models.header, "std::optional<std::string> id;");
}

void
testNoDate() {
  std::string document = spec(R"({"A":{"type":"object","required":["at","day"],"properties":{
    "at":{"type":"string","format":"date-time"},"day":{"type":"string","format":"date"},
    "when":{"type":"string","format":"date-time"},"days":{"type":"array","items":{"type":"string","format":"date"}},
    "call":{"type":"string","format":"time"}}}})");
  GeneratedModels models = generate(document);
  contains(models.header, "#include <chrono>");
  contains(models.header, "#include \"date/dateTime.hpp\"");
  contains(models.header, "anch::date::DateTime at{};");
  contains(models.header, "anch::date::Date day{};");
  contains(models.header, "std::optional<anch::date::DateTime> when;");
  contains(models.header, "std::vector<anch::date::Date> days;");
  contains(models.header, "std::optional<anch::date::OffsetTime> call;");
  contains(models.header, ".registerField(\"days\", &::model::A::days)");
  ModelOptions options;
  options.date = false;
  models = generate(document, options);
  anch::ut::assertThat(models.header.find("date/dateTime.hpp") == std::string::npos, "date/dateTime.hpp should not be included");
  contains(models.header, "std::string at;");
  contains(models.header, "std::optional<std::string> when;");
  contains(models.header, "std::optional<std::string> call;");
}

void
testPointers() {
  GeneratedModels models = generate(spec(R"({"N":{"type":"object","required":["self"],"properties":{
    "self":{"$ref":"#/components/schemas/N"},"list":{"type":"array","items":{"$ref":"#/components/schemas/N"}},
    "map":{"type":"object","additionalProperties":{"$ref":"#/components/schemas/N"}},"other":{"$ref":"#/components/schemas/O"}}},
    "O":{"type":"object","properties":{"a":{"type":"string"}}}})"));
  contains(models.header, "std::shared_ptr<N> self;");
  contains(models.header, "std::vector<N> list;");
  contains(models.header, "std::map<std::string,N> map;");
  contains(models.header, "std::optional<O> other;");
  // O is declared before N
  anch::ut::assertThat(models.header.find("struct O {") < models.header.find("struct N {"), "O should be declared before N");
}

void
testRequired() {
  GeneratedModels models = generate(spec(R"({"A":{"type":"object","required":["a","n","l","r"],"properties":{
    "a":{"type":"string"},"n":{"type":"string","nullable":true},"l":{"type":"array","items":{"type":"integer"}},
    "r":{"$ref":"#/components/schemas/A"},"o":{"type":"string"}}},
    "B":{"allOf":[{"$ref":"#/components/schemas/A"},{"type":"object","required":["b"],"properties":{"b":{"type":"boolean"}}}]}})"));
  contains(models.header, "std::string a;");
  contains(models.header, "std::optional<std::string> n;");
  contains(models.header, ".registerField(\"a\", &::model::A::a, anch::val::required)");
  contains(models.header, ".registerField(\"n\", &::model::A::n, anch::val::required)");
  contains(models.header, ".registerField(\"l\", &::model::A::l, anch::val::required)");
  contains(models.header, ".registerField(\"r\", &::model::A::r, anch::val::required)");
  contains(models.header, ".registerField(\"o\", &::model::A::o)\n");
  // allOf: inherited and own required properties
  contains(models.header, ".registerField(\"a\", &::model::B::a, anch::val::required)");
  contains(models.header, ".registerField(\"b\", &::model::B::b, anch::val::required)");
}

void
testConstraints() {
  std::string document = spec(R"({"Id":{"type":"string","minLength":1},"A":{"type":"object","properties":{
    "s":{"type":"string","minLength":1,"maxLength":64,"pattern":"^a+$"},"id":{"$ref":"#/components/schemas/Id"},
    "i":{"type":"integer","format":"int32","minimum":0,"maximum":100,"exclusiveMaximum":true},
    "u":{"type":"integer","maximum":18446744073709551615,"minimum":-9223372036854775808},"d":{"type":"number","multipleOf":0.01,"minimum":1e3},
    "l":{"type":"array","minItems":1,"maxItems":5,"uniqueItems":true,"items":{"$ref":"#/components/schemas/Id"}},
    "m":{"type":"object","minProperties":1,"maxProperties":3,"additionalProperties":{"type":"integer","minimum":0}},
    "e":{"type":"integer","enum":[1,2,9007199254740993]},"b":{"type":"boolean","enum":[true,null]},"uid":{"type":"string","format":"uuid","maxLength":36},
    "mail":{"type":"string","format":"email"},"esc":{"type":"string","pattern":"^\\d+\"$"}}}})");
  GeneratedModels models = generate(document);
  anch::ut::assertThat(models.warnings.size() == 1, "1 warning expected (u maximum outside int64_t range) ; found {}", models.warnings.size());
  contains(models.warnings[0], "A.u: maximum 18446744073709551615 is outside int64_t range");
  contains(models.header, ".registerField(\"s\", &::model::A::s, anch::val::minLength(1), anch::val::maxLength(64), "
	   "anch::val::pattern(\"^a+$\"))\n");
  contains(models.header, "Constraints: minLength 1, maxLength 64, pattern ^a+$");
  contains(models.header, ".registerField(\"mail\", &::model::A::mail, anch::val::format(\"email\"))\n");
  contains(models.header, ".registerField(\"esc\", &::model::A::esc, anch::val::pattern(\"^\\\\d+\\\"$\"))\n");
  contains(models.header, ".registerField(\"id\", &::model::A::id, anch::val::minLength(1))\n");
  contains(models.header, ".registerField(\"i\", &::model::A::i, anch::val::minimum(0), anch::val::exclusiveMaximum(100))\n");
  contains(models.header, ".registerField(\"u\", &::model::A::u, anch::val::minimum((-9223372036854775807 - 1)), anch::val::maximum(18446744073709551615u))\n");
  contains(models.header, ".registerField(\"d\", &::model::A::d, anch::val::minimum(1e3), anch::val::multipleOf(0.01))\n");
  contains(models.header, ".registerField(\"l\", &::model::A::l, anch::val::minItems(1), anch::val::maxItems(5), "
	   "anch::val::uniqueItems, anch::val::items(anch::val::minLength(1)))\n");
  contains(models.header, "Constraints: minItems 1, maxItems 5, uniqueItems, items: minLength 1");
  contains(models.header, ".registerField(\"m\", &::model::A::m, anch::val::minProperties(1), anch::val::maxProperties(3), "
	   "anch::val::items(anch::val::minimum(0)))\n");
  contains(models.header, ".registerField(\"e\", &::model::A::e, anch::val::allowed<int64_t>({1, 2, 9007199254740993}))\n");
  contains(models.header, "Allowed values: 1, 2, 9007199254740993");
  contains(models.header, ".registerField(\"b\", &::model::A::b, anch::val::allowed<bool>({true}))\n");
  contains(models.header, ".registerField(\"uid\", &::model::A::uid)\n");
  contains(models.header, "bool operator==(const A&) const = default;");
  // Allowed numbers: literals of the type of the property (other ones are refused in an initializer list when they are
  // not exactly a value of this type)
  GeneratedModels allowed = generate(spec(R"({"A":{"type":"object","properties":{
    "f":{"type":"number","format":"float","enum":[16777217,0.1,-2,1e5]},"d":{"type":"number","enum":[9007199254740993,18446744073709551615,0.5]},
    "over":{"type":"number","format":"float","enum":[1,1e300]},"under":{"type":"number","format":"float","enum":[1e-300]},
    "n":{"type":"number","enum":[1,"2"]}}}})"));
  contains(allowed.header, "anch::val::allowed<float>({16777217.0F, 0.1F, -2.0F, 1e5F}))\n");
  contains(allowed.header, "anch::val::allowed<double>({9007199254740993.0, 18446744073709551615.0, 0.5}))\n");
  contains(allowed.header, ".registerField(\"over\", &::model::A::over)\n");
  const std::vector<std::string> refused{"A.over: enum value 1e300 is not a float value: enum is not checked",
					 "A.under: enum value 1e-300 is not a float value: enum is not checked",
					 "A.n: enum value \"2\" is not a double value: enum is not checked"};
  for(const std::string& warning : refused) {
    anch::ut::assertThat(std::find(allowed.warnings.begin(), allowed.warnings.end(), warning) != allowed.warnings.end(),
			 "Warning '{}' expected", warning);
  }
  anch::ut::assertThat(allowed.warnings.size() == refused.size(), "{} warnings", allowed.warnings.size());
  // No constraints option
  ModelOptions options;
  options.constraints = false;
  models = generate(document, options);
  anch::ut::assertThat(models.header.find("anch::json::m") == std::string::npos && models.header.find("anch::val::items") == std::string::npos
		       && models.header.find("anch::val::allowed") == std::string::npos, "No constraint expected:\n{}", models.header);
  anch::ut::assertThat(models.header.find("Constraints:") == std::string::npos, "No constraint documentation expected");
}

void
testConstraintsWarnings() {
  std::string document = spec(R"({"A":{"type":"object","properties":{
    "i":{"type":"integer","minLength":1},"s":{"type":"string","minimum":1,"multipleOf":2},"d":{"type":"number","multipleOf":0},
    "e":{"type":"integer","format":"int32","enum":[1,2.5]},"f":{"type":"integer","format":"int32","enum":[1,3000000000]},
    "b":{"type":"array","uniqueItems":true,"items":{"type":"boolean"}},"x":{"type":"number","maximum":"10"},
    "p":{"type":"string","pattern":"([a-z]"}}}})");
  GeneratedModels models = generate(document);
  for(const char* warning : {"A.i: minLength is ignored for int64_t value", "A.s: minimum is ignored for std::string value",
			     "A.s: multipleOf is ignored for std::string value", "A.d: multipleOf has to be a strictly positive number: ignored",
			     "A.e: enum value 2.5 is not a int32_t value: enum is not checked",
			     "A.f: enum value 3000000000 is not a int32_t value: enum is not checked",
			     "A.b: uniqueItems is not supported for boolean arrays: ignored", "A.x: maximum is not a number: ignored",
			     "A.p: Pattern '([a-z]': missing ')' (character 7): ignored"}) {
    anch::ut::assertThat(std::find(models.warnings.begin(), models.warnings.end(), warning) != models.warnings.end(), "Warning '{}' not found", warning);
  }
  anch::ut::assertThat(models.warnings.size() == 9, "9 warnings expected ; found {}", models.warnings.size());
  contains(models.header, ".registerField(\"p\", &::model::A::p)\n");
  contains(models.header, ".registerField(\"i\", &::model::A::i)\n");
  contains(models.header, ".registerField(\"e\", &::model::A::e)\n");
  ModelOptions options;
  options.strict = true;
  // First error in the order of the document
  checkError<GeneratorError>([&]() { generate(document, options); }, "A.i: minLength is ignored for int64_t value");
}

// O1 (bounds outside double range) and O2 (inconsistent constraints, required property without definition)
void
testConstraintsInconsistent() {
  std::string document = spec(R"({"A":{"type":"object","required":["s","missing"],"properties":{
    "s":{"type":"string","minLength":5,"maxLength":2},"n":{"type":"number","minimum":10,"maximum":1},
    "x":{"type":"number","minimum":1,"maximum":1,"exclusiveMaximum":true},"ok":{"type":"number","minimum":1,"maximum":1},
    "v":{"type":"array","items":{"type":"string"},"minItems":3,"maxItems":1},
    "m":{"type":"object","additionalProperties":{"type":"string"},"minProperties":2,"maxProperties":1},
    "big":{"type":"number","minimum":1e400,"maximum":-1e400},"tiny":{"type":"number","multipleOf":1e-400},
    "huge":{"type":"integer","maximum":1)" + std::string(400, '0') + R"(},"e":{"type":"number","enum":[1,1e400]}}}})");
  GeneratedModels models = generate(document);
  for(const char* warning : {"A: required property 'missing' is not defined in properties",
			     "A.s: minLength 5 is greater than maxLength 2: no value is valid",
			     "A.n: minimum 10 and maximum 1 are inconsistent: no value is valid",
			     "A.x: minimum 1 and maximum 1 are inconsistent: no value is valid",
			     "A.v: minItems 3 is greater than maxItems 1: no value is valid",
			     "A.m: minProperties 2 is greater than maxProperties 1: no value is valid",
			     "A.big: minimum 1e400 is outside double range: ignored",
			     "A.big: maximum -1e400 is outside double range: ignored",
			     "A.tiny: multipleOf has to be a strictly positive number: ignored",
			     "A.e: enum value 1e400 is not a double value: enum is not checked"}) {
    anch::ut::assertThat(std::find(models.warnings.begin(), models.warnings.end(), warning) != models.warnings.end(), "Warning '{}' not found", warning);
  }
  anch::ut::assertThat(std::find_if(models.warnings.begin(), models.warnings.end(), [](const std::string& found) -> bool {
	return found.starts_with("A.huge: maximum 1000") && found.ends_with("is outside double range: ignored");
      }) != models.warnings.end(), "Warning for A.huge not found");
  anch::ut::assertThat(models.warnings.size() == 11, "11 warnings expected ; found {}", models.warnings.size());
  // Documentation lists the enum values, generated code does not use them
  anch::ut::assertThat(models.header.find("e400)") == std::string::npos && models.header.find("e400}") == std::string::npos,
		       "Bounds outside double range must not be generated:\n{}", models.header);
  contains(models.header, "anch::val::minLength(5), anch::val::maxLength(2)");
  ModelOptions options;
  options.strict = true;
  checkError<GeneratorError>([&]() { generate(document, options); }, "A: required property 'missing' is not defined in properties");
}

// O3: trigraphs in comments and string literals
void
testTrigraphs() {
  GeneratedModels models = generate(spec(R"({"A":{"type":"object","description":"Line ending with ??/","properties":{
    "s":{"type":"string","pattern":"^a??/$"},"e":{"type":"string","enum":["x??=y"]}}}})"));
  anch::ut::assertThat(models.header.find("??") == std::string::npos, "Trigraph in header:\n{}", models.header);
  anch::ut::assertThat(models.source.find("??") == std::string::npos, "Trigraph in source:\n{}", models.source);
  contains(models.header, "Line ending with ? ?/");
  contains(models.header, R"(anch::val::pattern("^a?\?/$"))");
  contains(models.header, R"(::model::AE::X_Y, "x?\?=y"})");
}

/*!
 * OpenAPI document with paths and schemas
 */
std::string
pathsSpec(const std::string& paths, const std::string& schemas = "{}") {
  return R"({"openapi":"3.0.3","info":{"title":"My pets","version":"1"},"paths":)" + paths + R"(,"components":{"schemas":)" + schemas + "}}";
}

void
testEndpoints() {
  std::string document = pathsSpec(R"({
    "/pets/{id}":{"parameters":[{"name":"id","in":"path","required":true,"schema":{"type":"integer","format":"int64"}}],
      "get":{"operationId":"get-pet","summary":"Get pet","parameters":[{"name":"full","in":"query","schema":{"type":"boolean"}}],
        "responses":{"200":{"description":"ok","content":{"application/json":{"schema":{"$ref":"#/components/schemas/Pet"}}}},"404":{"description":"no"}}},
      "post":{"operationId":"class","requestBody":{"content":{"application/json":{"schema":{"$ref":"#/components/schemas/Pet"}},"text/plain":{"schema":{"type":"string"}}}},
        "responses":{"202":{"description":"accepted"}}},
      "delete":{"responses":{"204":{"description":"deleted"}}}},
    "/pets":{"get":{"operationId":"listPets","parameters":[{"name":"q","in":"query","required":true,"schema":{"type":"string"}},
        {"name":"page","in":"query","schema":{"type":"integer","format":"int32"}}],
        "responses":{"200":{"description":"ok","content":{"application/json":{"schema":{"type":"array","items":{"$ref":"#/components/schemas/Pet"}}}}},
          "206":{"description":"partial","content":{"application/json":{"schema":{"type":"array","items":{"$ref":"#/components/schemas/Pet"}}}}}}},
      "put":{"operationId":"replace","requestBody":{"content":{"application/json":{"schema":{"type":"object","properties":{"a":{"type":"string"}}}}}},
        "responses":{"201":{"description":"ok","content":{"application/json":{"schema":{"type":"object","properties":{"b":{"type":"string"}}}}}}}}}})",
    R"({"Pet":{"type":"object","properties":{"name":{"type":"string"}}}})");
  ModelOptions options;
  options.server = true;
  options.client = true;
  GeneratedModels models = generate(document, options);
  // Service
  contains(models.serverHeader, "#include \"models.hpp\"");
  contains(models.serverHeader, "class MyPetsService {");
  contains(models.serverHeader, "virtual std::optional<Pet> getPet(int64_t id, const std::optional<bool>& full) = 0;");
  contains(models.serverHeader, "virtual void class_(int64_t id, const Pet& body) = 0;");
  contains(models.serverHeader, "virtual void deletePetsById(int64_t id) = 0;");
  contains(models.serverHeader, "virtual anch::rest::Response listPets(const std::string& q, const std::optional<int32_t>& page) = 0;");
  contains(models.serverHeader, "virtual ReplaceResponse replace(const ReplaceRequest& body) = 0;");
  contains(models.serverHeader, "void registerEndpoints(anch::rest::Api& api, MyPetsService& service);");
  // Registration
  contains(models.serverSource, "api.get(\"/pets/{id}\", [&service](const anch::rest::Request& request, int64_t id) -> std::optional<Pet> {\n"
	   "      return service.getPet(id, anch::rest::queryParameter<bool>(request, \"full\"));\n"
	   "    }).produces<anch::codec::Json>();");
  contains(models.serverSource, "api.post(\"/pets/{id}\", [&service](int64_t id, anch::rest::Body<Pet> body) -> void {\n"
	   "      service.class_(id, *body);\n"
	   "    }).consumes<anch::codec::Json>().status(anch::rest::Status::ACCEPTED);");
  contains(models.serverSource, "api.del(\"/pets/{id}\", [&service](int64_t id) -> void {");
  contains(models.serverSource, "return service.listPets(anch::rest::requiredQueryParameter<std::string>(request, \"q\"), "
	   "anch::rest::queryParameter<int32_t>(request, \"page\"));\n    });");
  contains(models.serverSource, ".consumes<anch::codec::Json>().produces<anch::codec::Json>().status(anch::rest::Status::CREATED);");
  // Inline models
  contains(models.header, "struct ReplaceRequest {");
  contains(models.header, "struct ReplaceResponse {");
  // Client
  contains(models.clientHeader, "class MyPetsClient {");
  contains(models.clientHeader, "std::optional<Pet> getPet(int64_t id, const std::optional<bool>& full = std::nullopt);");
  contains(models.clientHeader, "anch::rest::Response listPets(const std::string& q, const std::optional<int32_t>& page = std::nullopt);");
  contains(models.clientSource, "    anch::rest::Call<> call = _client.get(\"/pets/{id}\", id);\n"
	   "    if(full) {\n"
	   "      call.query(\"full\", *full);\n"
	   "    }\n"
	   "    try {\n"
	   "      return std::move(call).accept<anch::codec::Json>().as<Pet>();\n"
	   "    } catch(const anch::rest::HttpError& error) {\n"
	   "      if(error.getStatus() == anch::rest::Status::NOT_FOUND) {");
  contains(models.clientSource, "    call.body<anch::codec::Json>(body);\n    std::move(call).execute();");
  contains(models.clientSource, "    call.query(\"q\", q);\n");
  contains(models.clientSource, "    return std::move(call).send();");
  anch::ut::assertThat(models.warnings.size() == 1, "1 warning expected ; found {}", models.warnings.size());
  contains(models.warnings[0], "paths./pets/{id}.delete: operationId is missing, method is named deletePetsById");
  // Endpoints are generated only when asked
  models = generate(document);
  anch::ut::assertThat(models.serverHeader.empty() && models.clientHeader.empty(), "No endpoint expected");
  anch::ut::assertThat(models.header.find("ReplaceRequest") == std::string::npos, "Operations inline models are generated with endpoints only");
}

void
testForms() {
  std::string document = pathsSpec(R"({
    "/up":{"post":{"operationId":"upload","requestBody":{"content":{"multipart/form-data":{"schema":{"type":"object","required":["file","n"],
        "properties":{"file":{"type":"string","format":"binary"},"files":{"type":"array","items":{"type":"string","format":"binary"}},
          "n":{"type":"integer","format":"int32"},"ids":{"type":"array","items":{"type":"string","format":"uuid"}},
          "pet":{"$ref":"#/components/schemas/Pet"},"pets":{"type":"array","items":{"$ref":"#/components/schemas/Pet"}},
          "s":{"$ref":"#/components/schemas/S"},"b64":{"type":"string","format":"byte"}}}}}},"responses":{"204":{"description":"ok"}}}},
    "/pet":{"post":{"operationId":"pet","requestBody":{"content":{"application/json":{"schema":{"$ref":"#/components/schemas/Pet"}},
        "application/x-www-form-urlencoded":{"schema":{"$ref":"#/components/schemas/Pet"}},
        "multipart/form-data":{"schema":{"$ref":"#/components/schemas/Other"}}}},"responses":{"204":{"description":"ok"}}}},
    "/raw":{"post":{"operationId":"raw","requestBody":{"content":{"application/x-www-form-urlencoded":{}}},"responses":{"204":{"description":"ok"}}}},
    "/list":{"post":{"operationId":"list","requestBody":{"content":{"multipart/form-data":{"schema":{"type":"array","items":{"type":"string"}}}}},
        "responses":{"204":{"description":"ok"}}}}})",
    R"({"Pet":{"type":"object","required":["name"],"properties":{"name":{"type":"string","minLength":1},"tag":{"$ref":"#/components/schemas/Tag"}}},
      "Tag":{"type":"object","properties":{"v":{"type":"string"}}},
      "Other":{"type":"object","properties":{"o":{"type":"string"}}},"S":{"type":"string","enum":["a","b"]}})");
  ModelOptions options;
  options.server = true;
  options.client = true;
  GeneratedModels models = generate(document, options);
  // Models: files are anch::rest::Part (not mapped in JSON), other binary formats are unchanged
  contains(models.header, "#include \"rest/form.hpp\"");
  contains(models.header, "anch::rest::Part file{};");
  contains(models.header, "std::vector<anch::rest::Part> files;");
  contains(models.header, "std::optional<std::string> b64;");
  contains(models.header, "    // file: file (multipart/form-data part), not mapped in JSON\n    // files: file (multipart/form-data part), not mapped in JSON\n");
  anch::ut::assertThat(models.source.find("\"file\", &") == std::string::npos, "Files must not be registered in JSON mapper");
  // Form mappers
  contains(models.formsHeader, "#include \"models.hpp\"");
  contains(models.formsHeader, "struct FormMapper<::model::UploadRequest> {");
  contains(models.formsHeader, "struct FormMapper<::model::Pet> {");
  anch::ut::assertThat(models.formsHeader.find("FormMapper<::model::Tag>") == std::string::npos
		       && models.formsHeader.find("FormMapper<::model::Other>") == std::string::npos, "Only form bodies are mapped");
  contains(models.formsSource, "    anch::rest::addFormFile(form, \"file\", value.file);\n");
  contains(models.formsSource, "    value.file = anch::rest::requiredFormFile(form, \"file\");\n");
  contains(models.formsSource, "    value.files = anch::rest::formFiles(form, \"files\");\n");
  contains(models.formsSource, "    value.n = anch::rest::requiredFormField<int32_t>(form, \"n\");\n");
  contains(models.formsSource, "    value.ids = anch::rest::formFields<anch::UUID>(form, \"ids\");\n");
  contains(models.formsSource, "    if(value.pet) {\n      anch::rest::addJsonFormField(form, \"pet\", *value.pet, side);\n    }\n");
  contains(models.formsSource, "    value.pet = anch::rest::jsonFormField<::model::Pet>(form, \"pet\", side);\n");
  contains(models.formsSource, "    anch::rest::addJsonFormField(form, \"pets\", value.pets, side);\n");
  contains(models.formsSource, "    value.pets = anch::rest::jsonFormField<std::vector<::model::Pet>>(form, \"pets\", side).value_or(std::vector<::model::Pet>());\n");
  contains(models.formsSource, "    value.b64 = anch::rest::formField<std::string>(form, \"b64\");\n");
  contains(models.formsSource, "    anch::rest::checkFormConstraints(value, side);\n");
  // URL-encoded body: objects are not mapped
  contains(models.formsSource, "    value.name = anch::rest::requiredFormField<std::string>(form, \"name\");\n");
  // Endpoints
  contains(models.serverHeader, "#include \"models-forms.hpp\"");
  contains(models.serverSource, "#include \"codec/json.hpp\"\n#include \"codec/text.hpp\"\n\n#include \"rest/body.hpp\"\n#include \"rest/formCodec.hpp\"\n#include \"rest/multipartCodec.hpp\"\n");
  contains(models.serverSource, "api.post(\"/up\", [&service](anch::rest::Body<UploadRequest> body) -> void {");
  contains(models.serverSource, "}).consumes<anch::rest::Multipart>();");
  contains(models.serverSource, "}).consumes<anch::codec::Json>().consumes<anch::rest::FormUrlEncoded>();");
  contains(models.serverSource, "api.post(\"/raw\", [&service](anch::rest::Body<anch::rest::Form> body) -> void {");
  contains(models.serverHeader, "virtual void raw(const anch::rest::Form& body) = 0;");
  contains(models.clientSource, "    call.body<anch::rest::Multipart>(body);\n");
  contains(models.clientSource, "    call.body<anch::rest::FormUrlEncoded>(body);\n");
  // Warnings
  for(const char* warning : {"UploadRequest.s: form field of type S (form fields are strings, numbers, booleans, UUID and files, multipart/form-data "
			     "objects and arrays are JSON parts): not generated",
			     "Pet.tag: form field of type Tag (form fields are strings, numbers, booleans, UUID and files, multipart/form-data "
			     "objects and arrays are JSON parts): not generated",
			     "paths./pet.post: multipart/form-data request body is ignored (its schema is not the one of the other media types)",
			     "paths./list.post: form request body which is not an object: not generated"}) {
    anch::ut::assertThat(std::find(models.warnings.begin(), models.warnings.end(), warning) != models.warnings.end(), "Warning '{}' not found", warning);
  }
  anch::ut::assertThat(models.warnings.size() == 4, "4 warnings expected ; found {}", models.warnings.size());
  options.strict = true;
  checkError<GeneratorError>([&]() { generate(document, options); }, "paths./list.post: form request body which is not an object");
  // Without form body, forms files are generated without mapper
  options = ModelOptions();
  options.server = true;
  models = generate(pathsSpec("{}"), options);
  contains(models.formsHeader, "// No form body model");
  contains(models.formsSource, "// No form body model");
  anch::ut::assertThat(models.header.find("rest/form.hpp") == std::string::npos, "Models do not depend on anch-rest without files");
}

void
testRawBody() {
  std::string document = pathsSpec(R"({
    "/any":{"post":{"operationId":"any","requestBody":{"content":{"*/*":{"schema":{"type":"string","format":"binary"}}}},"responses":{"204":{"description":"ok"}}}},
    "/none":{"post":{"operationId":"none","requestBody":{"content":{}},"responses":{"204":{"description":"ok"}}}},
    "/png/{id}":{"put":{"operationId":"upload","parameters":[{"name":"id","in":"path","required":true,"schema":{"type":"integer","format":"int64"}},
        {"name":"q","in":"query","required":true,"schema":{"type":"string"}},{"name":"p","in":"query","schema":{"type":"integer","format":"int32"}}],
      "requestBody":{"description":"PNG image","content":{"image/png":{"schema":{"type":"string","format":"binary"}}}},
      "responses":{"200":{"description":"ok","content":{"application/json":{"schema":{"$ref":"#/components/schemas/Pet"}}}}}}},
    "/images":{"post":{"operationId":"images","requestBody":{"content":{"image/png":{},"image/jpeg":{}}},"responses":{"204":{"description":"ok"}}}},
    "/json":{"post":{"operationId":"json","requestBody":{"content":{"application/json":{}}},"responses":{"204":{"description":"ok"}}}},
    "/mixed":{"post":{"operationId":"mixed","requestBody":{"content":{"application/json":{"schema":{"$ref":"#/components/schemas/Pet"}},"image/png":{}}},
      "responses":{"204":{"description":"ok"}}}}})",
    R"({"Pet":{"type":"object","properties":{"name":{"type":"string"}}}})");
  ModelOptions options;
  options.server = true;
  options.client = true;
  GeneratedModels models = generate(document, options);
  anch::ut::assertThat(models.warnings.empty(), "No warning expected ; found {}", models.warnings.size());
  // Service: body stream and its content type
  contains(models.serverHeader, "#include <istream>\n");
  contains(models.serverHeader, "#include <string_view>\n");
  contains(models.serverHeader, "virtual void any(std::istream& body, std::string_view contentType) = 0;");
  contains(models.serverHeader, "virtual void none(std::istream& body, std::string_view contentType) = 0;");
  contains(models.serverHeader, "virtual Pet upload(int64_t id, std::istream& body, std::string_view contentType, const std::string& q, "
	   "const std::optional<int32_t>& p) = 0;");
  contains(models.serverHeader, "\\param body PNG image (stream)\n     * \\param contentType the request body content type (empty when absent)");
  contains(models.serverHeader, "virtual void json(std::istream& body, std::string_view contentType) = 0;");
  contains(models.serverHeader, "virtual void mixed(const Pet& body) = 0;");
  contains(models.serverSource, "#include \"rest/headers.hpp\"\n");
  contains(models.serverSource, "api.put(\"/png/{id}\", [&service](const anch::rest::Request& request, int64_t id, std::istream& body) -> Pet {\n"
	   "      return service.upload(id, body, request.getHeaders().get(anch::rest::header::CONTENT_TYPE).value_or(std::string_view()), "
	   "anch::rest::requiredQueryParameter<std::string>(request, \"q\"), anch::rest::queryParameter<int32_t>(request, \"p\"));\n"
	   "    }).produces<anch::codec::Json>();");
  contains(models.serverSource, "}).consumes<anch::codec::Json>();");
  // Client: raw body with the declared content type by default
  contains(models.clientHeader, "Pet upload(int64_t id, anch::rest::RawBody body, const std::string& q, const std::optional<int32_t>& p = std::nullopt);");
  contains(models.clientHeader, "\\param body PNG image (stream sent as is, content type image/png by default)");
  contains(models.clientSource, "    if(body.contentType.empty()) {\n      body.contentType = \"image/png\";\n    }\n    call.body(std::move(body));\n");
  for(const char* op : {"any", "none", "images"}) {
    contains(models.clientSource, std::string("MyPetsClient::") + op + "(anch::rest::RawBody body) {\n    anch::rest::Call<> call = _client.post(\"/" + op
	     + "\");\n    if(body.contentType.empty()) {\n      body.contentType = \"application/octet-stream\";");
  }
  contains(models.clientSource, "body.contentType = \"application/json\";");
}

void
testEndpointsWarnings() {
  std::string document = pathsSpec(R"({
    "/a/{x}.json":{"get":{"operationId":"a","parameters":[{"name":"x","in":"path","required":true,"schema":{"type":"string"}}],"responses":{}}},
    "/b/{y}":{"get":{"operationId":"b","responses":{}}},
    "/c":{"get":{"operationId":"c","parameters":[{"name":"t","in":"query","schema":{"type":"array","items":{"type":"string"}}}],"responses":{}},
      "post":{"operationId":"d","requestBody":{"content":{"application/xml":{"schema":{"type":"string"}}}},"responses":{}},
      "put":{"operationId":"e","parameters":[{"name":"X-Id","in":"header","schema":{"type":"string"}}],"responses":{}},
      "options":{"responses":{}}},
    "/f/{s}":{"get":{"operationId":"f","parameters":[{"name":"s","in":"path","required":true,"schema":{"$ref":"#/components/schemas/S"}}],"responses":{}}}})",
    R"({"S":{"type":"string","enum":["a","b"]}})");
  ModelOptions options;
  options.server = true;
  options.api = "Test";
  GeneratedModels models = generate(document, options);
  for(const char* warning : {"paths./a/{x}.json.get: path segment '{x}.json' (anch-rest parameters are whole segments): not generated",
			     "paths./b/{y}.get: path parameter 'y' is not declared: not generated",
			     "paths./c.get: query parameter 't' of type std::vector<std::string> (anch-rest parameters are strings, numbers, booleans and UUID): not generated",
			     "paths./c.put: header parameter 'X-Id' is not generated",
			     "paths./c.options: HEAD, OPTIONS and TRACE methods (HEAD is served by GET routes): not generated",
			     "paths./f/{s}.get: path parameter 's' of type S (anch-rest parameters are strings, numbers, booleans and UUID): not generated"}) {
    anch::ut::assertThat(std::find(models.warnings.begin(), models.warnings.end(), warning) != models.warnings.end(), "Warning '{}' not found", warning);
  }
  anch::ut::assertThat(models.warnings.size() == 6, "6 warnings expected ; found {}", models.warnings.size());
  contains(models.serverHeader, "class TestService {");
  contains(models.serverHeader, "virtual void d(std::istream& body, std::string_view contentType) = 0;");
  contains(models.serverHeader, "virtual void e() = 0;");
  anch::ut::assertThat(models.serverHeader.find(" a(") == std::string::npos && models.serverHeader.find(" c(") == std::string::npos,
		       "Unsupported operations should not be generated");
  // Strict mode
  options.strict = true;
  checkError<GeneratorError>([&]() { generate(document, options); }, "paths./a/{x}.json.get: path segment '{x}.json'");
  // Invalid API name
  ModelOptions invalid;
  invalid.server = true;
  invalid.api = "my-api";
  checkError<GeneratorError>([&]() { generate(document, invalid); }, "Invalid API name 'my-api'");
}

void
testXml() {
  // XML generated: xml objects in schemas
  const std::string document = spec(R"({"A":{"type":"object","xml":{"name":"a","namespace":"urn:a","prefix":"p"},"properties":{
    "id":{"type":"integer","format":"int32","xml":{"attribute":true}},
    "label":{"type":"string","xml":{"name":"title","namespace":"urn:b"}},
    "list":{"type":"array","xml":{"wrapped":true,"name":"items"},"items":{"type":"string","xml":{"name":"item"}}},
    "plain":{"type":"array","items":{"type":"string"}},
    "codes":{"type":"array","xml":{"attribute":true},"items":{"type":"string"}},
    "other":{"type":"string","xml":{"wrapped":true}},
    "spaced":{"type":"array","xml":{"namespace":"urn:c"},"items":{"type":"string","xml":{"namespace":"urn:d"}}},
    "map":{"type":"object","additionalProperties":{"type":"string"}},
    "b":{"$ref":"#/components/schemas/B"}}},
    "B":{"type":"object","properties":{"x":{"type":"string"}}}})");
  GeneratedModels models = generate(document);
  contains(models.header, "#include \"xml/fieldOptions.hpp\"\n");
  contains(models.header, ".registerField(\"id\", &::model::A::id, anch::xml::attribute)\n");
  contains(models.header, ".registerField(\"label\", &::model::A::label, anch::xml::name(\"title\"), anch::xml::ns(\"urn:b\"))\n");
  contains(models.header, ".registerField(\"list\", &::model::A::list, anch::xml::wrapped(\"items\"), anch::xml::name(\"item\"))\n");
  contains(models.header, ".registerField(\"plain\", &::model::A::plain)\n");
  contains(models.header, ".registerField(\"codes\", &::model::A::codes)\n");
  contains(models.header, ".registerField(\"other\", &::model::A::other)\n");
  contains(models.header, ".registerField(\"spaced\", &::model::A::spaced, anch::xml::ns(\"urn:c\"))\n");
  contains(models.header, "struct anch::xml::Element<::model::A> {\n  static constexpr std::string_view name = \"a\";\n"
	   "  static constexpr std::string_view ns = \"urn:a\";\n};");
  contains(models.header, "struct anch::xml::Element<::model::B> {\n  static constexpr std::string_view name = \"B\";\n};");
  for(const char* warning : {"A: xml prefix is ignored (anch-xml chooses the prefixes)",
			     "A.codes: xml attribute is ignored for arrays, maps and objects (XML attributes are scalars)",
			     "A.other: xml wrapped is ignored for values which are not arrays",
			     "A.spaced: xml namespace of the items is ignored (the array has another one)",
			     "A.map: map is written in XML as entry elements with key and value elements"}) {
    anch::ut::assertThat(std::find(models.warnings.begin(), models.warnings.end(), warning) != models.warnings.end(),
			 "Warning '{}' not found", warning);
  }
  anch::ut::assertThat(models.warnings.size() == 5, "5 warnings expected ; found {}", models.warnings.size());
  ModelOptions options;
  options.strict = true;
  checkError<GeneratorError>([&]() { generate(document, options); }, "A.codes: xml attribute is ignored");
  // --no-xml: nothing in XML
  options.strict = false;
  options.xml = false;
  models = generate(document, options);
  anch::ut::assertThat(models.header.find("xml") == std::string::npos && models.warnings.empty(), "No XML expected");
  // Without xml object nor XML body: no XML, unless forced (--xml)
  const std::string plain = spec(R"({"C":{"type":"object","properties":{"x":{"type":"string"}}}})");
  anch::ut::assertThat(generate(plain).header.find("xml") == std::string::npos, "No XML expected");
  options.xml = true;
  contains(generate(plain, options).header, "struct anch::xml::Element<::model::C> {\n  static constexpr std::string_view name = \"C\";\n};");
  // XML bodies: detected, objects with the XML codecs, other ones as raw streams
  options = ModelOptions();
  options.server = true;
  options.api = "Test";
  models = generate(pathsSpec(R"({"/c":{
    "post":{"operationId":"add","requestBody":{"content":{"application/json":{"schema":{"$ref":"#/components/schemas/C"}},
      "text/xml":{"schema":{"$ref":"#/components/schemas/C"}}}},
      "responses":{"200":{"description":"ok","content":{"application/xml":{"schema":{"type":"array","items":{"$ref":"#/components/schemas/C"}}}}}}},
    "put":{"operationId":"raw","requestBody":{"content":{"application/xml":{"schema":{"type":"string"}}}},"responses":{}},
    "patch":{"operationId":"other","requestBody":{"content":{"application/json":{"schema":{"$ref":"#/components/schemas/C"}},
      "application/xml":{"schema":{"$ref":"#/components/schemas/D"}}}},"responses":{}}}})",
    R"({"C":{"type":"object","properties":{"x":{"type":"string"}}},"D":{"type":"object","properties":{"y":{"type":"string"}}}})"), options);
  contains(models.header, "struct anch::xml::Element<::model::C> {");
  contains(models.serverSource, "#include \"codec/xml.hpp\"\n");
  contains(models.serverSource, ".consumes<anch::codec::Json>().consumes<anch::codec::XmlText>().produces<anch::codec::Xml>()");
  contains(models.serverHeader, "virtual void raw(std::istream& body, std::string_view contentType) = 0;");
  anch::ut::assertThat(models.warnings.size() == 1 && models.warnings.front()
		       == "paths./c.patch: application/xml request body is ignored (its schema is not the one of the other media types)",
		       "Unexpected warnings: {}", models.warnings.size());
}

void
testXsd() {
  const std::string document = spec(R"({"A":{"type":"object","required":["x"],"properties":{
    "x":{"type":"string","maxLength":3,"pattern":"^a"},"b":{"$ref":"#/components/schemas/B"}}},
    "B":{"type":"object","xml":{"namespace":"urn:b"},"properties":{"y":{"type":"integer","format":"int32","minimum":1}}}})");
  ModelOptions options;
  // Without xsd option: no schema
  anch::ut::assertThat(generate(document, options).schemas.empty(), "No schema expected");
  // Schemas imply XML: one schema by namespace
  options.xsd = true;
  GeneratedModels models = generate(document, options);
  contains(models.header, "struct anch::xml::Element<::model::A> {");
  anch::ut::assertThat(models.schemas.size() == 2, "2 schemas expected: {}", models.schemas.size());
  anch::ut::assertThat(models.schemas[0].ns.empty() && models.schemas[0].location == "models.xsd"
		       && models.schemas[1].ns == "urn:b" && models.schemas[1].location == "urn_b.xsd", "Locations");
  // Fields are in the namespace of the element of their object: B is anonymous in A
  contains(models.schemas[0].content, "<xs:element name=\"b\" minOccurs=\"0\" nillable=\"true\">\n        <xs:complexType>");
  contains(models.schemas[0].content, "<xs:element name=\"A\" type=\"A\"/>");
  contains(models.schemas[0].content, "<xs:maxLength value=\"3\"/>");
  contains(models.schemas[1].content, "<xs:element name=\"B\" type=\"tns:B\"/>");
  contains(models.schemas[1].content, "<xs:minInclusive value=\"1\"/>");
  anch::ut::assertThat(std::find(models.warnings.begin(), models.warnings.end(),
				 "/A/x: pattern (ECMAScript) '^a' is not expressed by the schema") != models.warnings.end(),
		       "Pattern warning expected");
  // Warnings about inherited properties are written once
  models = generate(spec(R"({"A":{"type":"object","properties":{"m":{"type":"object","additionalProperties":{"type":"string"}},
    "l":{"type":"array","xml":{"attribute":true,"prefix":"p"},"items":{"type":"string"}}}},"B":{"allOf":[{"$ref":"#/components/schemas/A"}]},
    "C":{"allOf":[{"$ref":"#/components/schemas/B"}]}})"), options);
  anch::ut::assertThat(models.warnings == std::vector<std::string>{
      "A.m: map is written in XML as entry elements with key and value elements",
      "A.l: xml attribute is ignored for arrays, maps and objects (XML attributes are scalars)",
      "A.l: xml prefix is ignored (anch-xml chooses the prefixes)"}, "3 warnings expected: {}", models.warnings.size());
  // Files of multipart bodies have no XML representation
  ModelOptions server = options;
  server.server = true;
  models = generate(R"({"openapi":"3.0.3","info":{"title":"T","version":"1"},"paths":{"/up":{"post":{"operationId":"upload",
    "requestBody":{"content":{"multipart/form-data":{"schema":{"$ref":"#/components/schemas/Upload"}}}},"responses":{"204":{"description":"ok"}}}}},
    "components":{"schemas":{"Upload":{"type":"object","properties":{"file":{"type":"string","format":"binary"},"title":{"type":"string"}}}}}})",
		    server);
  anch::ut::assertThat(models.schemas.size() == 1, "1 schema expected: {}", models.schemas.size());
  contains(models.schemas[0].content, "<xs:element name=\"title\"");
  anch::ut::assertThat(models.schemas[0].content.find("\"file\"") == std::string::npos, "Unexpected file:\n{}", models.schemas[0].content);
  // Schemas need XML
  options.xml = false;
  checkError<GeneratorError>([&]() { generate(document, options); }, "XML schemas need the XML representation");
  // Recursion in another namespace than the one of the model element
  options.xml = std::nullopt;
  checkError<GeneratorError>([&]() {
    generate(spec(R"({"C":{"type":"object","properties":{"c":{"$ref":"#/components/schemas/C","xml":{"namespace":"urn:c"}}}}})"),
	     options);
  }, "XML schemas: /C/c/c: recursive XML type");
}

void
testSecurityWarnings() {
  auto document = [](const std::string& security) {
    return R"({"openapi":"3.0.3","info":{"title":"T","version":"1"},"paths":{"/a":{"get":{"operationId":"a","security":)" + security
      + R"(,"responses":{}}}},"components":{"securitySchemes":{"basic":{"type":"http","scheme":"basic"},
	"oauth":{"type":"oauth2","flows":{}},"digest":{"type":"http","scheme":"digest"},"key":{"type":"apiKey","name":"k","in":"body"}}}})";
  };
  ModelOptions options;
  options.server = true;
  options.client = true;
  // Unknown scheme and invalid API key
  checkError<GeneratorError>([&]() { generate(document(R"([{"missing":[]}])"), options); }, "paths./a.get: security scheme 'missing' is not declared");
  checkError<GeneratorError>([&]() { generate(document(R"([{"key":[]}])"), options); }, "apiKey without name or with invalid location 'body'");
  // Unsupported schemes and requirements: operation not generated
  for(const auto& [security, warning] : {std::pair<std::string, std::string>{R"([{"digest":[]}])", "paths./a.get: security scheme 'digest' of type http digest: not generated"},
					 {R"([{"basic":[],"oauth":[]}])", "paths./a.get: security requirement with several schemes (every scheme required at once): not generated"}}) {
    GeneratedModels models = generate(document(security), options);
    anch::ut::assertThat(models.warnings == std::vector<std::string>{warning}, "Warning '{}' expected", warning);
    anch::ut::assertThat(models.serverSource.find("api.get(") == std::string::npos, "Operation must not be generated without its security");
  }
  // Scopes not checked
  GeneratedModels loose = generate(document(R"([{"oauth":["read"]},{"basic":[]}])"), options);
  anch::ut::assertThat(loose.warnings == std::vector<std::string>{"paths./a.get: scopes are not checked (another security requirement has no scope)"},
		       "Scopes warning expected");
  contains(loose.serverSource, ".schemes({\"Basic\", \"Bearer\"});");
  contains(loose.clientHeader, "- digest: http digest (not supported)");
  // Strict mode
  options.strict = true;
  checkError<GeneratorError>([&]() { generate(document(R"([{"digest":[]}])"), options); }, "security scheme 'digest' of type http digest");
  checkError<GeneratorError>([&]() { generate(document(R"([{"oauth":["read"]},{"basic":[]}])"), options); }, "scopes are not checked");
  // No security
  GeneratedModels open = generate(R"({"openapi":"3.0.3","info":{"title":"T","version":"1"},"paths":{"/a":{"get":{"operationId":"a","responses":{}}}}})", options);
  anch::ut::assertThat(open.serverSource.find(".schemes(") == std::string::npos && open.serverSource.find(".anonymous()") == std::string::npos,
		       "No route rule without security");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH OAS generator unit tests")
    .description("Test OpenAPI document parsing and models generation")
    .add("spec-version", testVersion)
    .add("spec-invalid-json", testInvalidJson)
#ifdef ANCH_OAS_TEST_NO_YAML
    .add("spec-yaml-not-built", testYamlNotBuilt)
#endif
    .add("gen-unknown-reference", testUnknownReference)
    .add("gen-external-reference", testExternalReference)
    .add("gen-strict", testStrict)
    .add("gen-options", testOptions)
    .add("gen-member-names", testMemberNames)
    .add("gen-type-names", testTypeNames)
    .add("gen-enum-values", testEnumValues)
    .add("gen-recursive-alias", testRecursiveAlias)
    .add("gen-inherited-warnings", testInheritedWarnings)
    .add("gen-recursive-allof", testRecursiveAllOf)
    .add("gen-no-uuid", testNoUuid)
    .add("gen-no-date", testNoDate)
    .add("gen-pointers", testPointers)
    .add("gen-required", testRequired)
    .add("gen-constraints", testConstraints)
    .add("gen-constraints-warnings", testConstraintsWarnings)
    .add("gen-constraints-inconsistent", testConstraintsInconsistent)
    .add("gen-trigraphs", testTrigraphs)
    .add("gen-endpoints", testEndpoints)
    .add("gen-endpoints-warnings", testEndpointsWarnings)
    .add("gen-security-warnings", testSecurityWarnings)
    .add("gen-forms", testForms)
    .add("gen-raw-body", testRawBody)
    .add("gen-xml", testXml)
    .add("gen-xsd", testXsd)
    ;
}

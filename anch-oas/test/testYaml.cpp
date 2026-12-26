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
 * YAML documents: same code as the JSON ones, positions of the errors, format of the input
 */
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "json/mappingError.hpp"
#include "oas/modelGenerator.hpp"
#include "oas/spec.hpp"
#include "yaml/mappingError.hpp"

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::oas::GeneratedModels;
using anch::oas::ModelOptions;
using anch::yaml::ErrorCode;

namespace {

  /*! Generate models, server and client from a document */
  GeneratedModels
  generate(const std::string& document) {
    std::istringstream input(document);
    ModelOptions options;
    options.server = true;
    options.client = true;
    return anch::oas::generateModels(anch::oas::parse(input), options);
  }

  /*! Check that two documents give the same code and the same warnings */
  void
  checkSame(std::string_view name, const std::string& document, const std::string& reference) {
    const GeneratedModels found = generate(document);
    const GeneratedModels expected = generate(reference);
    for(const auto& [part, content] : {std::pair("header", &GeneratedModels::header),
				       std::pair("source", &GeneratedModels::source),
				       std::pair("server header", &GeneratedModels::serverHeader),
				       std::pair("server source", &GeneratedModels::serverSource),
				       std::pair("client header", &GeneratedModels::clientHeader),
				       std::pair("client source", &GeneratedModels::clientSource),
				       std::pair("forms header", &GeneratedModels::formsHeader),
				       std::pair("forms source", &GeneratedModels::formsSource)}) {
      anch::ut::assertThat(!(expected.*content).empty(), "{}: empty {}", name, part);
      anch::ut::assertThat(found.*content == expected.*content, "{}: other {}:\n{}\nexpected:\n{}", name, part,
			   found.*content, expected.*content);
    }
    anch::ut::assertThat(found.warnings == expected.warnings, "{}: other warnings", name);
  }

  /*! Check the message of the error raised for a document */
  template<typename E>
  void
  checkError(const std::string& document, std::string_view expected) {
    try {
      generate(document);
    } catch(const E& error) {
      anch::ut::assertThat(std::string_view(error.what()).find(expected) != std::string_view::npos,
			   "'{}': '{}' expected, '{}' found", document, expected, error.what());
      return;
    }
    anch::ut::assertThat(false, "'{}': no error", document);
  }

}

void
testDocument() {
  checkSame("document", R"(%YAML 1.2
---
# Comments, texts on several lines, aliases, names and values without quotes
openapi: 3.0.3
info:
  title: Pet store
  version: 1.2.0   # not a number
  description: |
    Not read: "quotes", {braces}
      and # signs
x-common:
  id: &id
    type: string
    format: uuid
  error: &error
    description: Error
    content:
      text/plain: {schema: {type: string}}
paths:
  /pets/{id}:
    parameters:
    - name: id
      in: path
      required: true
      schema: *id
    get:
      operationId: getPet
      summary: >-
        A pet,
        by identifier
      responses:
        200:
          description: The pet
          content:
            application/json:
              schema: {$ref: '#/components/schemas/Pet'}
        404: *error
components:
  schemas:
    Pet:
      type: object
      description: |
        A pet.

        With several paragraphs.
      required: [id, name]
      properties:
        id: *id
        name:
          type: string
          minLength: 1
          maxLength: 0x20
          pattern: ^[^#:]+$
        state: {type: string, enum: [on, off, yes, no, 2024-02-29]}
        born: {type: string, format: date, example: 2024-02-29}
        weight:
          type: number
          minimum: .5
          exclusiveMinimum: True
          nullable: true
        parent: {$ref: "#/components/schemas/Pet"}
)", R"({
  "openapi": "3.0.3",
  "info": {"title": "Pet store", "version": "1.2.0"},
  "paths": {
    "/pets/{id}": {
      "parameters": [{"name": "id", "in": "path", "required": true, "schema": {"type": "string", "format": "uuid"}}],
      "get": {
        "operationId": "getPet",
        "summary": "A pet, by identifier",
        "responses": {
          "200": {"description": "The pet", "content": {"application/json": {"schema": {"$ref": "#/components/schemas/Pet"}}}},
          "404": {"description": "Error", "content": {"text/plain": {"schema": {"type": "string"}}}}
        }
      }
    }
  },
  "components": {
    "schemas": {
      "Pet": {
        "type": "object",
        "description": "A pet.\n\nWith several paragraphs.\n",
        "required": ["id", "name"],
        "properties": {
          "id": {"type": "string", "format": "uuid"},
          "name": {"type": "string", "minLength": 1, "maxLength": 32, "pattern": "^[^#:]+$"},
          "state": {"type": "string", "enum": ["on", "off", "yes", "no", "2024-02-29"]},
          "born": {"type": "string", "format": "date"},
          "weight": {"type": "number", "minimum": 0.5, "exclusiveMinimum": true, "nullable": true},
          "parent": {"$ref": "#/components/schemas/Pet"}
        }
      }
    }
  }
})");
}

void
testJsonDocuments() {
  // YAML 1.2 includes JSON: the marker of the document gives the format
  for(const std::string name : {"petstore.json", "forms.json", "secured.json", "library.json"}) {
    std::ifstream file(name);
    const std::string json((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    anch::ut::assertThat(!json.empty(), "{} not found", name);
    checkSame(name, "---\n" + json, json);
  }
}

void
testErrors() {
  struct Case {
    std::string yaml;
    ErrorCode code;
    std::string_view message;
  };
  const std::string start = "openapi: 3.0.3\ninfo: {title: T, version: '1'}\n";
  const std::string schema = start + "components:\n  schemas:\n    A:\n";
  for(const Case& test : {
      // Values which do not have the expected type
      Case{"openapi: 3.0\n", ErrorCode::INVALID_FORMAT, "line 1, column 10: /openapi: unexpected number"},
      Case{"openapi: 3.0.3\ninfo:\n  title: T\n  version: 1.0\n", ErrorCode::INVALID_FORMAT,
	   "line 4, column 12: /info/version: unexpected number"},
      Case{schema + "      nullable: yes\n", ErrorCode::INVALID_FORMAT,
	   "line 6, column 17: /components/schemas/A/nullable: unexpected string"},
      Case{schema + "      title: true\n", ErrorCode::INVALID_FORMAT,
	   "line 6, column 14: /components/schemas/A/title: unexpected boolean"},
      Case{start + "security:\n- oauth: [read, ~]\n", ErrorCode::INVALID_FORMAT,
	   "line 4, column 17: /security/0/oauth/1: unexpected null"},
      Case{schema + "      type: {a: b}\n", ErrorCode::INVALID_FORMAT,
	   "line 6, column 13: /components/schemas/A/type: Unexpected character '{'"},
      // Position in the array, after other values
      Case{schema + "      description: d\n      allOf:\n      - {properties: {a: {}, b: [1, 2]}}\n      - type: 12\n",
	   ErrorCode::INVALID_FORMAT, "line 8, column 33: /components/schemas/A/allOf/0/properties/b: Unexpected character '['"},
      Case{schema + "      description: d\n      allOf:\n      - properties: {a: {type: string}}\n      - type: 12\n",
	   ErrorCode::INVALID_FORMAT, "line 9, column 15: /components/schemas/A/allOf/1/type: unexpected number"},
      // Names with the special characters of the path
      Case{start + "paths:\n  /a: {}\n  /a~b/{c}:\n    get: {deprecated: 1}\n", ErrorCode::INVALID_FORMAT,
	   "line 6, column 23: /paths/~1a~0b~1{c}/get/deprecated: unexpected number"},
      // Value of an alias: position of the alias
      Case{start + "x-a: &a\n  nullable: 'no'\ncomponents:\n  schemas:\n    A: *a\n", ErrorCode::INVALID_FORMAT,
	   "line 7, column 8: /components/schemas/A/nullable: unexpected string"},
      // The integers reader stops before the dot: position of the object
      Case{schema + "      minProperties: 1.5\n", ErrorCode::INVALID_FORMAT,
	   "line 6, column 7: /components/schemas/A: Unexpected character '.'"},
      // Root value
      Case{"text\n", ErrorCode::INVALID_FORMAT, "line 1, column 1: unexpected string"},
      Case{"- a\n", ErrorCode::INVALID_FORMAT, "line 1, column 1: Unexpected character '['"},
      // Merge keys, even where the fields are not read
      Case{start + "x-a: &a {required: [b]}\ncomponents:\n  schemas:\n    A:\n      <<: *a\n      type: object\n",
	   ErrorCode::UNSUPPORTED, "line 7, column 7: merge keys ('<<') are not supported"},
      Case{start + "x-a: &a {b: c}\nx-d: {<<: *a}\n", ErrorCode::UNSUPPORTED,
	   "line 4, column 7: merge keys ('<<') are not supported"},
      // Errors of anch-yaml
      Case{schema + "      type: object\n     title: T\n", ErrorCode::INVALID_FORMAT, "line 7, column 6: "},
      Case{schema + "      type: object\n      type: string\n", ErrorCode::DUPLICATED_FIELD, "line 7, column 7: "},
      Case{schema + "      items: *unknown\n", ErrorCode::INVALID_FORMAT, "line 6, column 14: "},
      Case{schema + "      example: .inf\n", ErrorCode::UNSUPPORTED, "line 6, column 16: "},
      Case{start + "---\n" + start, ErrorCode::UNSUPPORTED, "line 4, column 1: "}}) {
    try {
      generate(test.yaml);
    } catch(const anch::yaml::MappingError& error) {
      anch::ut::assertThat(std::string_view(error.what()).starts_with(test.message), "'{}': '{}' expected, '{}' found",
			   test.yaml, test.message, error.what());
      anch::ut::assertThat(error.getErrorCode() == test.code, "'{}': other error code", test.yaml);
      continue;
    }
    anch::ut::assertThat(false, "'{}': no error", test.yaml);
  }
  // Not an OpenAPI 3.0 document
  checkError<std::invalid_argument>("openapi: 3.1.0\n", "Unsupported OpenAPI version 3.1.0");
  checkError<std::invalid_argument>("swagger: '2.0'\n", "'openapi' field not found");
  checkError<std::invalid_argument>("# nothing\n", "'openapi' field not found");
}

void
testFormat() {
  const std::string json = R"({"openapi": "3.0.3", "info": {"title": "T", "version": "1"}})";
  // JSON: '{' after white spaces
  checkSame("white spaces", " \t\r\n\n " + json, json);
  checkError<anch::json::MappingError>("\n{openapi: 3.0.3}", "Unexpected character 'o'");
  checkError<anch::json::MappingError>("", "Unexpected end of data");
  checkError<anch::json::MappingError>(" \n", "Unexpected end of data");
  // YAML: anything else
  checkSame("byte order mark", "\xEF\xBB\xBF" + json, json);
  checkSame("comment", "# Comment\n" + json, json);
  checkSame("flow", "---\n{openapi: 3.0.3, info: {title: T, version: '1'}}", json);
  checkSame("quotes", "\"openapi\": \"3.0.3\"\n'info': {title: T, version: '1'}\n", json);
  // White spaces before the first field are its indentation
  checkSame("indentation", "\n\n  openapi: 3.0.3\n  info:\n    title: T\n    version: '1'\n", json);
  checkError<anch::yaml::MappingError>("\n\n  openapi: 3.0.3\n  info:\n    version: 1.0\n",
				       "line 5, column 14: /info/version: unexpected number");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH OAS YAML unit tests")
    .description("Test OpenAPI documents in YAML format")
    .add("yaml-document", testDocument)
    .add("yaml-json-documents", testJsonDocuments)
    .add("yaml-errors", testErrors)
    .add("yaml-format", testFormat)
    ;
}

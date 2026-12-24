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
#include "bench.hpp"

#include <format>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

#include "yaml/json.hpp"
#include "yaml/readerContext.hpp"

namespace {

  /*!
   * OpenAPI document: operations with parameters, texts and references, and their schemas
   *
   * \param paths the number of paths
   *
   * \return the YAML text
   */
  std::string
  openapi(std::size_t paths) {
    std::string yaml = R"(openapi: 3.0.3
info:
  title: Pets # generated document
  version: "1.0"
  description: |
    Pets of the shop,
    with their *owners*.
paths:
)";
    for(std::size_t i = 0 ; i < paths ; ++i) {
      yaml += std::format(R"(  /pets-{0}/{{id}}:
    get:
      operationId: getPet{0}
      summary: Find a pet by its identifier
      tags: [pets, "group-{0}"]
      parameters:
        - name: id
          in: path
          required: true
          schema: {{type: string, format: uuid}}
        - name: limit
          in: query
          description: >-
            Maximum number of items,
            on several lines
          schema:
            type: integer
            minimum: 1
            maximum: 100
      responses:
        '200':
          description: The pet
          content:
            application/json:
              schema:
                $ref: '#/components/schemas/Pet{0}'
        default:
          description: "Error \"{0}\""
)", i);
    }
    yaml += "components:\n  schemas:\n";
    for(std::size_t i = 0 ; i < paths ; ++i) {
      yaml += std::format(R"(    Pet{0}:
      type: object
      required:
        - id
        - name
      properties:
        id:
          type: string
          format: uuid
        name:
          type: string
          maxLength: 80
          example: Rex the dog
        weight:
          type: number
          example: 12.5
        vaccinated:
          type: boolean
          default: false
)", i);
    }
    return yaml;
  }

  /*!
   * Read every event of a text
   *
   * \param yaml the text
   *
   * \return the number of events
   */
  std::size_t
  read(std::string_view yaml) {
    anch::yaml::ReaderContext reader(yaml);
    std::size_t events = 0;
    while(reader.next() != anch::yaml::EventType::END_STREAM) {
      ++events;
    }
    return events;
  }

}

int
main(int argc, char** argv) {
  anch::bench::Runner runner("anch-yaml", argc, argv);
  const std::string small = openapi(2);
  const std::string large = openapi(500);
  const std::string json = anch::yaml::toJson(large);
  for(const auto& [name, yaml] : {std::pair("openapi-2", &small), std::pair("openapi-500", &large),
				  std::pair("json-500", &json)}) {
    runner.run(std::format("read/{}", name), [yaml]() {
      const std::size_t events = read(*yaml);
      anch::bench::keep(events);
    });
    runner.run(std::format("to-json/{}", name), [yaml]() {
      const std::string converted = anch::yaml::toJson(*yaml);
      anch::bench::keep(converted);
    });
  }
  std::istringstream input(large);
  runner.run("to-json/openapi-500-streams", [&input]() {
    input.clear();
    input.seekg(0);
    std::ostringstream output;
    anch::yaml::toJson(input, output);
    anch::bench::keep(output);
  });
  runner.note(std::format("openapi-2: {} bytes, openapi-500: {} bytes, json-500: {} bytes", small.size(), large.size(),
			  json.size()));
  return runner.finish();
}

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
// Example of anch-oas documentation (page_oas): validation of JSON values and of HTTP responses by a description read at
// run time
#include <chrono>
#include <fstream>
#include <iostream>
#include <istream>
#include <string_view>

#include "json/json.hpp"
#include "json/value.hpp"
#include "oas/validator.hpp"

namespace {

  void
  compare(const anch::oas::Validator& validator) {
    //! [response]
    const anch::oas::HttpResponse response = {
      .status = 200,
      .headers = {{"Content-Type", "application/json; charset=utf-8"}},
      .body = R"({"id":7,"name":"Rex","status":"lost"})"
    };
    const anch::oas::ResponseValidation result = validator.validateResponse("GET", "/pets/{id}", response);
    for(const anch::oas::Difference& difference : result.differences) {
      if(difference.kind == anch::oas::Difference::Kind::SCHEMA) {
	std::cout << "Body, '" << difference.path.pointer() << "': ";
      }
      std::cout << difference.message << std::endl;
    }
    //! [response]
  }

  void
  validate(std::istream& description, std::string_view body) {
    //! [validate]
    anch::json::MappingOptions reading;
    reading.deserialize_max_discard_char = -1; // the description has spaces and line breaks
    const anch::oas::Validator validator(anch::json::parse(description, reading));
    const anch::json::Value* const schema = validator.document().resolve("/components/schemas/Pet");
    if(schema == nullptr) {
      std::cerr << "The description has no schema Pet" << std::endl;
      return;
    }
    const anch::oas::Validation result = validator.validate(*schema, anch::json::parse(body), anch::oas::Direction::RESPONSE);
    for(const anch::oas::Violation& violation : result.violations) {
      std::cout << '\'' << violation.path.pointer() << "' " << violation.keyword << ": " << violation.message << std::endl;
    }
    if(!result.complete) {
      std::cout << "Some parts of the value have not been checked" << std::endl;
    }
    //! [validate]
    compare(validator);
  }

  void
  validate(const anch::json::Value& description, const anch::json::Value& value) {
    //! [options]
    anch::oas::ValidatorOptions options;
    options.max_violations = 1;
    options.max_duration = std::chrono::milliseconds(500);
    options.formats = {{"email", [](std::string_view text) { return text.contains('@'); }}}; // the only format to check
    const anch::oas::Validator validator(description, options);
    //! [options]
    const anch::oas::Validation result = validator.validate(validator.document(), value);
    std::cout << result.violations.size() << " violation" << std::endl;
  }

}

int
main(int argc, char** argv) {
  std::ifstream description((argc > 1) ? argv[1] : "petstore.json");
  validate(description, R"({"id":1.5,"status":"lost"})");
  validate(anch::json::Object{{"items", anch::json::Object{{"format", "email"}}}}, anch::json::Array{"a@b", "c", "d"});
  return 0;
}

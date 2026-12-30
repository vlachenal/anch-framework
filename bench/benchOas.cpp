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
#include <string>
#include <string_view>
#include <utility>

#include "json/value.hpp"
#include "oas/validator.hpp"

namespace {

  /*! Endpoint of the users and their schemas: patterns, references, choices */
  constexpr std::string_view DOCUMENT = R"({"paths":{"/users":{"get":{"responses":{"200":{"headers":{"X-Total":{"required":true}},)"
    R"("content":{"application/json":{"schema":{"$ref":"#/components/schemas/Users"}}}},"default":{"description":"Error"}}}}},)"
    R"("components":{"schemas":{)"
    R"("Users":{"type":"array","items":{"$ref":"#/components/schemas/User"}},)"
    R"("User":{"type":"object","required":["id","name","email","roles"],"additionalProperties":false,"properties":{)"
    R"("id":{"type":"string","pattern":"^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$"},)"
    R"("name":{"type":"string","minLength":1,"maxLength":200},"email":{"type":"string","pattern":"^[^@\\s]+@[^@\\s]+$"},)"
    R"("age":{"type":"integer","minimum":0,"maximum":150},"balance":{"type":"number","multipleOf":0.01},)"
    R"("roles":{"type":"array","uniqueItems":true,"items":{"type":"string","enum":["reader","writer","admin"]}},)"
    R"("contact":{"oneOf":[{"$ref":"#/components/schemas/Phone"},{"$ref":"#/components/schemas/Address"}]},)"
    R"("manager":{"allOf":[{"type":"object","required":["href"]}],"nullable":true}}},)"
    R"("Phone":{"type":"object","required":["phone"],"properties":{"phone":{"type":"string"}}},)"
    R"("Address":{"type":"object","required":["street","city"],"properties":{"street":{"type":"string"},"city":{"type":"string"}}}}}})";

  /*!
   * JSON text of users
   *
   * \param count the number of users
   *
   * \return an array
   */
  std::string
  users(std::size_t count) {
    std::string res;
    for(std::size_t i = 0 ; i < count ; ++i) {
      res += std::format(R"({}{{"id":"{:08x}-0000-4000-8000-000000000000","name":"User {}","email":"user{}@example.com",)"
			 R"("age":{},"balance":{}.25,"roles":["reader","admin"],"contact":{},"manager":{}}})",
			 i == 0 ? '[' : ',', i, i, i, i % 100, i % 1000,
			 i % 2 == 0 ? R"({"phone":"+33 1 23 45 67 89"})" : R"({"street":"1 rue X","city":"Paris"})",
			 i % 3 == 0 ? "null" : R"({"href":"/users/1"})");
    }
    return res + ']';
  }

}

int
main(int argc, char** argv) {
  anch::bench::Runner runner("anch-oas", argc, argv);
  const anch::oas::Validator validator(anch::json::parse(DOCUMENT));
  const anch::json::Value& schema = *validator.document().resolve("/components/schemas/Users");
  const std::string text = users(1000);
  const anch::json::Value large = anch::json::parse(text);
  const anch::json::Value small = anch::json::parse(users(1));
  anch::json::Value refused = small;
  refused.find(0)->object()->set("contact", 1).set("age", -1);
  for(const auto& [name, value] : {std::pair("users-1", &std::as_const(small)), std::pair("users-1000", &std::as_const(large)),
				  std::pair("refused-1", &std::as_const(refused))}) {
    runner.run(std::format("validate/{}", name), [&validator, &schema, value]() {
      const anch::oas::Validation result = validator.validate(schema, *value);
      anch::bench::keep(result);
    });
  }
  runner.run("read-and-validate/users-1000", [&validator, &schema, &text]() {
    const anch::oas::Validation result = validator.validate(schema, anch::json::parse(text));
    anch::bench::keep(result);
  });
  const std::string one = users(1);
  for(const auto& [name, body] : {std::pair("no-body", std::string_view()), std::pair("users-1", std::string_view(one)),
				  std::pair("users-1000", std::string_view(text))}) {
    const anch::oas::HttpResponse response = {.status = 200, .headers = {{"X-Total", "1"}, {"Content-Type", "application/json"}}, .body = body};
    runner.run(std::format("validate-response/{}", name), [&validator, &response]() {
      const anch::oas::ResponseValidation result = validator.validateResponse("GET", "/users", response);
      anch::bench::keep(result);
    });
  }
  runner.note(std::format("users-1000: {} bytes", text.size()));
  return runner.finish();
}

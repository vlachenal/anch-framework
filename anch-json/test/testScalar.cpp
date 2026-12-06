/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2012 Vincent Lachenal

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
// Value types mapped by anch::ScalarMapping and field options of other formats
#include "json/json.hpp"
#include "mapping.hpp"

#include <array>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::json::ErrorCode;
using anch::json::MappingError;

namespace {

  enum class Status {
    AVAILABLE,
    SOLD,
    LOST
  };

  struct Code {
    int value = 0;
  };

  struct Order {
    std::string id;
    Status status = Status::AVAILABLE;
    std::optional<Status> previous;
    std::vector<Status> history;
    std::map<std::string, Status> byShop;
    Code code;
  };

  // Option of another format
  struct OtherFormat {
    using FieldOption = void;
  };

}

template<>
struct anch::ScalarMapping<Status> {
  static constexpr std::array values{
    anch::ScalarValue<Status>{Status::AVAILABLE, "available"},
    anch::ScalarValue<Status>{Status::SOLD, "sold"}
  };
};

template<>
struct anch::ScalarMapping<Code> {
  static std::string toString(const Code& code) {
    return "C" + std::to_string(code.value);
  }
  static Code fromString(std::string_view text) {
    if(!text.starts_with('C') || text.size() < 2) {
      throw std::invalid_argument("invalid code '" + std::string(text) + "'");
    }
    return Code{std::stoi(std::string(text.substr(1)))};
  }
};

template<>
struct anch::Mapping<Order> {
  static void
  registerObject(anch::ObjectMapper<Order> auto& mapper) {
    mapper
      .registerField("id", &Order::id, anch::val::required, OtherFormat(), anch::val::minLength(2))
      .registerField("status", &Order::status, OtherFormat())
      .registerField("previous", &Order::previous)
      .registerField("history", &Order::history)
      .registerField("byShop", &Order::byShop)
      .registerField("code", &Order::code)
      ;
  }
};

namespace {

  template<typename F>
  ErrorCode
  errorOf(F function) {
    try {
      function();
    } catch(const MappingError& error) {
      return error.getErrorCode();
    }
    throw std::logic_error("MappingError expected");
  }

  Order
  read(const std::string& json) {
    std::istringstream input(json);
    return anch::json::deserialize<Order>(input);
  }

}

void
testRoundTrip() {
  Order order;
  order.id = "o1";
  order.status = Status::SOLD;
  order.previous = Status::AVAILABLE;
  order.history = {Status::AVAILABLE, Status::SOLD};
  order.byShop = {{"paris", Status::SOLD}};
  order.code = Code{42};
  const std::string json = anch::json::serialize(order);
  const std::string expected = R"({"id":"o1","status":"sold","previous":"available","history":["available","sold"],)"
    R"("byShop":{"paris":"sold"},"code":"C42"})";
  anch::ut::assertThat(json == expected, "Unexpected JSON {}", json);
  Order copy = read(json);
  anch::ut::assertTrue(copy.status == Status::SOLD && copy.previous == Status::AVAILABLE && copy.history == order.history
		       && copy.byShop == order.byShop && copy.code.value == 42, "Values read by their text");
  anch::ut::assertTrue(anch::json::serialize(std::vector<Status>{Status::SOLD}) == R"(["sold"])", "Collection of mapped values");
}

void
testErrors() {
  anch::ut::assertTrue(errorOf([]() { read(R"({"id":"o1","status":"SOLD"})"); }) == ErrorCode::INVALID_FORMAT, "Unknown text");
  anch::ut::assertTrue(errorOf([]() { read(R"({"id":"o1","status":1})"); }) == ErrorCode::INVALID_FORMAT, "Number instead of text");
  anch::ut::assertTrue(errorOf([]() { read(R"({"id":"o1","code":"X1"})"); }) == ErrorCode::INVALID_FORMAT, "Invalid code");
  Order lost;
  lost.id = "o2";
  lost.status = Status::LOST;
  anch::ut::assertTrue(errorOf([&lost]() { anch::json::serialize(lost); }) == ErrorCode::INVALID_FORMAT, "Value without text");
}

void
testFieldOptions() {
  anch::ut::assertTrue(read(R"({"id":"o1"})").id == "o1", "Field with an option of another format");
  anch::ut::assertTrue(errorOf([]() { read(R"({"id":"o"})"); }) == ErrorCode::CONSTRAINT_VIOLATION,
		       "Constraints given with a field option are checked");
  anch::ut::assertTrue(errorOf([]() { read(R"({"status":"sold"})"); }) == ErrorCode::MISSING_FIELD,
		       "Required given with a field option is checked");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH JSON scalar mapping unit tests")
    .description("Test value types mapped by anch::ScalarMapping and field options of other formats")
    .add("scalar-round-trip", testRoundTrip)
    .add("scalar-errors", testErrors)
    .add("field-options", testFieldOptions)
    ;
}

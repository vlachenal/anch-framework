/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2025 Vincent Lachenal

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
#include "json/reader.hpp"

#include <sstream>
#include <deque>
#include <any>
#include <limits>
#include <string>
#include <vector>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

#include "events/observer.hpp"

using anch::json::ErrorCode;
using anch::json::EventType;
using anch::json::JSONItem;
using anch::json::MappingError;

class PrintObserver: public anch::events::Observer<JSONItem> {

  virtual void handle(const anch::events::Event<JSONItem>& event) noexcept {
    switch(event.body.getType()) {
    case EventType::BEGIN_OBJECT:
      std::cout << '{';
      break;
    case EventType::END_OBJECT:
      std::cout << '}';
      break;
    case EventType::BEGIN_ARRAY:
      std::cout << '[';
      break;
    case EventType::END_ARRAY:
      std::cout << ']';
      break;
    case EventType::TRUE:
      std::cout << "true";
      break;
    case EventType::FALSE:
      std::cout << "false";
      break;
    default:
      std::cout << "plop ";
    }
  }

};

class ErrorObserver: public anch::events::Observer<anch::json::MappingError> {

  virtual void handle(const anch::events::Event<anch::json::MappingError>& event) noexcept {
    std::cerr << "Parsing error: " << event.body.what() << std::endl;
    std::exit(1);
  }

};

void
testPrintAll() {
  //const std::string totoRes = "{\"plop\":\"plop\",\"plip\":\"plip\",\"plap\":42,\"plup\":false,\"tata\":{\"ploum\":\"ploum\",\"view\":\"VIEW\",\"num_set\":[1,2,3],\"str_vector\":[\"4\",\"5\",\"6\"]},\"plep\":2.2,\"plyp\":3.3,\"self\":{\"plop\":\"self\",\"plip\":\"self_plip\",\"plap\":24,\"plup\":true,\"tata\":{\"ploum\":\"\",\"view\":\"\",\"num_set\":[],\"str_vector\":[]},\"plep\":5.5,\"plyp\":6.6,\"ptr\":\"self\",\"class\":\"Toto\"},\"ptr\":\"plop\",\"class\":\"Toto\"}";
  const std::string totoRes = "{\"plop\":\"plop\",\"plip\":\"plip\",\"plap\":42,\"plup\":false}";
  std::deque<std::any> expected = {
    EventType::BEGIN_OBJECT,
    "plop",
    "plop",
    "plip",
    "plip",
    "plap",
    42,
    "plup",
    EventType::FALSE,
    EventType::END_OBJECT
  };
  PrintObserver print;
  ErrorObserver error;
  std::istringstream iss(totoRes);
  anch::json::Reader reader(iss, anch::json::DEFAULT_MAPPING_OPTIONS);
  reader.itemObs().addObserver(print);
  reader.errorObs().addObserver(error);
  reader.parse();
}

/*! Numbers and errors notified by the reader */
class NumbersObserver: public anch::events::Observer<JSONItem>, public anch::events::Observer<MappingError> {
public:
  std::vector<double> numbers;
  std::vector<ErrorCode> errors;

  void
  handle(const anch::events::Event<JSONItem>& event) noexcept override {
    if(event.body.getType() == EventType::NUMBER) {
      numbers.push_back(std::any_cast<double>(event.body.getValue()));
    }
  }

  void
  handle(const anch::events::Event<MappingError>& event) noexcept override {
    errors.push_back(event.body.getErrorCode());
  }

  /*! Read a JSON text */
  explicit NumbersObserver(const std::string& json) {
    std::istringstream input(json);
    anch::json::Reader reader(input, anch::json::DEFAULT_MAPPING_OPTIONS);
    reader.itemObs().addObserver(*this);
    reader.errorObs().addObserver(*this);
    reader.parse();
  }
};

void
testNumbers() {
  const NumbersObserver found("[0,-42,2.5,-1.25e+3,5E-1,1.7976931348623157e308]");
  const std::vector<double> expected = {0., -42., 2.5, -1250., .5, std::numeric_limits<double>::max()};
  anch::ut::assertTrue(found.errors.empty(), "Unexpected error");
  anch::ut::assertThat(found.numbers.size() == expected.size(), "{} numbers", found.numbers.size());
  for(std::size_t i = 0 ; i < expected.size() ; ++i) {
    anch::ut::assertThat(found.numbers[i] == expected[i], "{} expected, {} found", expected[i], found.numbers[i]);
  }
}

void
testNumbersOutOfRange() {
  // No value is notified for a number which a double can not have
  for(const std::string number : {"1e400", "-1e400", "1e-400"}) {
    const NumbersObserver found("{\"a\":1,\"b\":" + number + ",\"c\":2}");
    anch::ut::assertThat(found.numbers == std::vector<double>{1.}, "{}: {} numbers", number, found.numbers.size());
    anch::ut::assertThat(found.errors == std::vector<ErrorCode>{ErrorCode::POTENTIAL_OVERFLOW}, "{}: {} errors",
			 number, found.errors.size());
  }
}

void
testInvalidNumbers() {
  // Texts which std::from_chars reads, or not, and which JSON forbids: no value is notified
  for(const std::string number : {"1.", "-1.", "0.", "-.5", "1.e5", "0.E1", "1e", "1e+", "1.5e-", "-", "-e1", "01",
				  "-00"}) {
    for(const std::string& json : {"[" + number + "]", "{\"a\":" + number + "}"}) {
      const NumbersObserver found(json);
      anch::ut::assertThat(found.numbers.empty(), "{}: {} numbers", json, found.numbers.size());
      anch::ut::assertThat(found.errors == std::vector<ErrorCode>{ErrorCode::INVALID_FORMAT}, "{}: {} errors",
			   json, found.errors.size());
    }
  }
}

void
testArraySeparators() {
  const NumbersObserver valid("[1,2,[3],4]");
  anch::ut::assertThat(valid.numbers == std::vector<double>{1., 2., 3., 4.}, "{} numbers", valid.numbers.size());
  anch::ut::assertTrue(valid.errors.empty(), "Unexpected error");
  // Values are notified until the invalid separator
  for(const std::string json : {"[1;2]", "[1}2]", "[1:2]", "[1x2]", "[1\"a\",2]", "[1[2]]", "[1.0.2]", "[1-2]", "[1",
				"{\"a\":[1;2]}", "[[1;2]]"}) {
    const NumbersObserver found(json);
    anch::ut::assertThat(found.numbers == std::vector<double>{1.}, "{}: {} numbers", json, found.numbers.size());
    anch::ut::assertThat(found.errors == std::vector<ErrorCode>{ErrorCode::UNEXPECTED_FIELD}, "{}: {} errors",
			 json, found.errors.size());
  }
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH JSON reader unit tests")
    .description("Test AnCH JSON reader library")
    .add("reader-print-all", testPrintAll)
    .add("reader-numbers", testNumbers)
    .add("reader-numbers-out-of-range", testNumbersOutOfRange)
    .add("reader-invalid-numbers", testInvalidNumbers)
    .add("reader-array-separators", testArraySeparators)
    ;
}

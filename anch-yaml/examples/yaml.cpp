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
// anch-yaml documentation examples (anch-yaml.dox): conversion to JSON, reader context, SAX reader
#include "yaml/json.hpp"
#include "yaml/reader.hpp"
#include "yaml/readerContext.hpp"

#include "events/observer.hpp"
#include "json/json.hpp"

#include <iostream>
#include <sstream>
#include <string>
#include <vector>

struct Pet {
  std::string name;
  int32_t age;
};

template<>
struct anch::Mapping<Pet> {
  static void
  registerObject(anch::ObjectMapper<Pet> auto& mapper) {
    mapper
      .registerField("name", &Pet::name, anch::val::required)
      .registerField("age", &Pet::age)
      ;
  }
};

//! [sax observers]
// Prints the names of the fields
class FieldsObserver: public anch::events::Observer<anch::yaml::YAMLItem> {
  void
  handle(const anch::events::Event<anch::yaml::YAMLItem>& event) noexcept override {
    const anch::yaml::YAMLItem& item = event.body;
    if(item.getType() == anch::yaml::EventType::FIELD) {
      std::cout << std::string(2 * item.getDepth(), ' ') << item.getText() << std::endl;
    }
  }
};

// Errors are notified to their observers: parse() does not throw
class ErrorObserver: public anch::events::Observer<anch::yaml::MappingError> {
  void
  handle(const anch::events::Event<anch::yaml::MappingError>& event) noexcept override {
    std::cerr << "Invalid document: " << event.body.what() << std::endl;
  }
};
//! [sax observers]

int
main() {
  //! [json]
  const std::string shop = R"(# Pets of the shop
pets:
  - &rex
    name: Rex
    age: 3
    tags: [dog, "1234"]
  - name: Félix
    friend: *rex
    notes: |
      Sleeps all day.
)";
  // {"pets":[{"name":"Rex","age":3,"tags":["dog","1234"]},{"name":"Félix","friend":{"name":"Rex",...},...}]}
  const std::string json = anch::yaml::toJson(shop); // or an input stream
  anch::yaml::toJson(shop, std::cout);
  //! [json]
  std::cout << std::endl << json.size() << " characters" << std::endl;
  //! [errors]
  // Document received from a client
  anch::yaml::MappingOptions options;
  options.max_payload = 1024 * 1024;
  options.accept_version_1_1 = false;
  try {
    anch::yaml::toJson("name: Rex\nage: 3\nname: Félix", options);
  } catch(const anch::yaml::MappingError& error) {
    std::cout << error.what() << std::endl; // line 3, column 1: field 'name' is duplicated
  }
  //! [errors]
  //! [objects]
  // Pet is described by anch::Mapping<Pet>
  std::istringstream pets(anch::yaml::toJson("- name: Rex\n  age: 3\n- name: Félix\n  age: 5"));
  std::vector<Pet> list;
  anch::json::deserialize(list, pets);
  //! [objects]
  std::cout << list.size() << " pets, " << list.back().name << " is " << list.back().age << std::endl;
  //! [context]
  anch::yaml::ReaderContext reader(shop); // or an input stream
  while(reader.next() != anch::yaml::EventType::END_STREAM) {
    if(reader.event() != anch::yaml::EventType::FIELD) {
      continue;
    }
    if(reader.text() == "friend") {
      reader.skip(); // the friend is not a pet of the list
    } else if(reader.text() == "name") {
      reader.next();
      std::cout << reader.text() << ", line " << reader.line() << std::endl; // Rex, line 4 ; Félix, line 7
    }
  }
  //! [context]
  //! [sax]
  FieldsObserver fields;
  ErrorObserver errors;
  std::istringstream input(shop);
  anch::yaml::Reader sax(input); // or a text
  sax.itemObs().addObserver(fields);
  sax.errorObs().addObserver(errors);
  sax.parse();
  //! [sax]
  return 0;
}

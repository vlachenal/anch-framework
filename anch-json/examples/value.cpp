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
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>

#include "json/json.hpp"
#include "json/mappingError.hpp"
#include "json/value.hpp"

//! [mapping]
struct Event {
  std::string type;
  anch::json::Value data; // its content depends on the type
};

template<>
struct anch::Mapping<Event> {
  static void
  registerObject(anch::ObjectMapper<Event> auto& mapper) {
    mapper
      .registerField("type", &Event::type, anch::val::required)
      .registerField("data", &Event::data);
  }
};
//! [mapping]

void
read(std::string_view json) {
  //! [read]
  anch::json::MappingOptions options;
  options.deserialize_max_discard_char = -1; // the document has spaces
  const anch::json::Value order = anch::json::parse(json, options); // anch::json::MappingError when invalid
  const anch::json::Value* name = order.resolve("/items/1/name"); // JSON Pointer
  if(name != nullptr && name->text() != nullptr) {
    std::cout << "second item: " << *name->text() << std::endl;
  }
  const anch::json::Value* total = order.find("total"); // written 25.00
  if(total != nullptr && total->number() != nullptr) {
    const anch::json::Number& number = *total->number();
    std::cout << number.text() << ' ' << (number == 25) << ' ' << number.to<int>().value_or(0) << std::endl;
  }
  //! [read]
}

void
build() {
  //! [build]
  anch::json::Object order{
    {"id", 42},
    {"paid", true},
    {"items", anch::json::Array{"book", "pen"}}
  };
  order.set("total", anch::json::Number("25.00")).set("paid", false);
  order.find("items")->array()->push_back(anch::json::Object{{"name", "bag"}});
  order.remove("id");
  std::cout << anch::json::serialize(order) << std::endl;
  //! [build]
}

void
map() {
  //! [map]
  std::istringstream input(R"({"type":"moved","data":{"from":[0,1.50],"to":null}})");
  const Event event = anch::json::deserialize<Event>(input);
  std::cout << event.type << ' ' << anch::json::serialize(event.data) << std::endl;
  //! [map]
}

int
main() {
  read(R"({ "id": 42, "items": [ {"name": "book"}, {"name": "pen"} ], "total": 25.00 })");
  build();
  map();
  return 0;
}

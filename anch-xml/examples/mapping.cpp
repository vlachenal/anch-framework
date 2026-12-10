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
// anch-xml documentation examples (anch-xml.dox): objects mapping
#include "xml/xml.hpp"

#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

//! [model]
struct Pet {
  int id = 0;
  std::string name;
  std::vector<std::string> tags;
  std::optional<std::string> owner;
};

// Common description of the formats (JSON, CSV, XML, ...), with XML field options
template<>
struct anch::Mapping<Pet> {
  static void
  registerObject(anch::ObjectMapper<Pet> auto& mapper) {
    mapper
      .registerField("id", &Pet::id, anch::xml::attribute, anch::val::required)
      .registerField("name", &Pet::name, anch::val::required, anch::val::maxLength(32))
      // JSON "tags" array, XML <tags><tag>...</tag></tags>
      .registerField("tags", &Pet::tags, anch::xml::wrapped("tags"), anch::xml::name("tag"))
      .registerField("owner", &Pet::owner) // absent when empty
      ;
  }
};
//! [model]

//! [element]
template<>
struct anch::xml::Element<Pet> {
  static constexpr std::string_view name = "pet";
  static constexpr std::string_view ns = "urn:example:pets"; // optional
};
//! [element]

int
main() {
  //! [serialize]
  Pet rex{1, "Rex", {"dog", "brown"}, std::nullopt};
  anch::xml::MappingOptions options;
  options.prettify_nbs = 2;
  std::cout << anch::xml::serialize(rex, options);
  // <pet xmlns="urn:example:pets" id="1"><name>Rex</name><tags><tag>dog</tag><tag>brown</tag></tags></pet>
  //! [serialize]
  //! [deserialize]
  std::istringstream input(R"(<pet xmlns="urn:example:pets" id="2"><name>Médor</name><owner>Jane</owner></pet>)");
  Pet medor = anch::xml::deserialize<Pet>(input);
  std::cout << medor.name << " belongs to " << medor.owner.value_or("nobody") << std::endl;
  //! [deserialize]
  //! [errors]
  std::istringstream invalid(R"(<pet xmlns="urn:example:pets"><name>Félix</name></pet>)");
  try {
    anch::xml::deserialize<Pet>(invalid);
  } catch(const anch::xml::MappingError& error) {
    std::cout << error.getPath() << ": " << error.what() << std::endl; // /pet/@id: line 1, column ...
  }
  //! [errors]
  //! [collections]
  std::vector<Pet> pets{rex, medor};
  options.collection_name = "pets";
  const std::string document = anch::xml::serialize(pets, options); // <pets><pet .../><pet .../></pets>
  std::istringstream all(document);
  std::vector<Pet> read;
  anch::xml::deserialize(read, all, options);
  //! [collections]
  std::cout << read.size() << " pets" << std::endl;
  return 0;
}

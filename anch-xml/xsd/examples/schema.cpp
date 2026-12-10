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
// anch-xml documentation examples (anch-xml.dox): XML schemas
#include "xsd/generator.hpp"
#include "xsd/validator.hpp"

#include <iostream>
#include <optional>
#include <string>
#include <vector>

struct Pet {
  int id = 0;
  std::string name;
  std::vector<std::string> tags;
  std::optional<std::string> owner;
};

template<>
struct anch::Mapping<Pet> {
  static void
  registerObject(anch::ObjectMapper<Pet> auto& mapper) {
    mapper
      .registerField("id", &Pet::id, anch::xml::attribute, anch::val::required, anch::val::minimum(1))
      .registerField("name", &Pet::name, anch::val::required, anch::val::maxLength(32))
      .registerField("tag", &Pet::tags, anch::xml::wrapped("tags"), anch::val::maxItems(5))
      .registerField("owner", &Pet::owner, anch::val::format("email"))
      ;
  }
};

template<>
struct anch::xml::Element<Pet> {
  static constexpr std::string_view name = "pet";
  static constexpr std::string_view ns = "urn:example:pets";
};

int
main() {
  //! [generate]
  // One schema by namespace (here urn:example:pets), named by anch::xsd::defaultLocation
  anch::xsd::Generated generated = anch::xsd::generate<Pet>();
  anch::xml::MappingOptions options;
  options.prettify_nbs = 2;
  for(const auto& [uri, schema] : generated.schemas.schemas()) {
    std::cout << schema.location << ":\n" << anch::xsd::write(schema, options) << std::endl;
  }
  // Constraints without facet are annotations: "/pet/owner: format 'email' is not expressed by the schema"
  for(const std::string& warning : generated.warnings) {
    std::cerr << warning << std::endl;
  }
  //! [generate]
  //! [validate]
  // Schemas compiled once, documents validated in a stream: the first error is raised with its path
  anch::xsd::Validator validator(generated.schemas);
  validator.validate(R"(<pet xmlns="urn:example:pets" id="1"><name>Rex</name></pet>)");
  try {
    validator.validate(R"(<pet xmlns="urn:example:pets" id="0"><name>Rex</name></pet>)");
  } catch(const anch::xml::MappingError& error) {
    std::cerr << error.what() << std::endl; // line 1, column 37: /pet/@id: '0' does not respect minInclusive 1
  }
  //! [validate]
  //! [describe]
  // Documents described at run time (anch-oas-gen does it for OpenAPI models): same rules as generate<Pet>()
  anch::xsd::Descriptions descriptions;
  anch::xsd::ObjectDescription& owner = descriptions.objects["owner"];
  owner.element = anch::xsd::ElementDescription{"owner", "urn:example:owners"};
  anch::xsd::FieldDescription email;
  email.name = "email";
  email.required = true;
  email.value.simple.maxLength(64);
  email.value.simple.format("email"); // annotation and warning: not a facet
  owner.fields.push_back(email);
  descriptions.roots.push_back("owner");
  anch::xsd::Generated owners = anch::xsd::generate(descriptions);
  std::cout << anch::xsd::write(*owners.schemas.find("urn:example:owners"), options) << std::endl;
  //! [describe]
  return 0;
}

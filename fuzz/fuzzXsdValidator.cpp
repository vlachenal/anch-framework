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
/*
 * XML schemas validator fuzzer: a document read as objects is valid for the schemas generated from their descriptions,
 * as the document written from these objects; the validator does not fail on other documents.
 */
#include "xml/xml.hpp"
#include "xml/xsd/generator.hpp"
#include "xml/xsd/validator.hpp"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace {

  struct Price {
    std::string currency;
    double amount = 0;
    bool
    operator==(const Price& other) const {
      return currency == other.currency
	&& (amount == other.amount || (std::isnan(amount) && std::isnan(other.amount)));
    }
  };

  struct Pet {
    int64_t id = 0;
    std::string name;
    std::optional<uint16_t> age;
    std::vector<std::string> tags;
    std::vector<int> scores;
    std::optional<Price> price;
    std::map<std::string, std::string> attributes;
    std::string note;
    bool vaccinated = false;
    std::shared_ptr<Pet> parent;

    bool
    operator==(const Pet& other) const {
      return id == other.id && name == other.name && age == other.age && tags == other.tags
	&& scores == other.scores && price == other.price && attributes == other.attributes && note == other.note
	&& vaccinated == other.vaccinated
	&& ((!parent && !other.parent) || (parent && other.parent && *parent == *other.parent));
    }
  };

}

template<>
struct anch::Mapping<Price> {
  static void
  registerObject(anch::ObjectMapper<Price> auto& mapper) {
    mapper
      .registerField("currency", &Price::currency, anch::xml::attribute, anch::val::required)
      .registerField("amount", &Price::amount, anch::xml::text)
      ;
  }
};

template<>
struct anch::Mapping<Pet> {
  static void
  registerObject(anch::ObjectMapper<Pet> auto& mapper) {
    mapper
      .registerField("id", &Pet::id, anch::xml::attribute, anch::val::required)
      .registerField("name", &Pet::name, anch::val::required, anch::val::maxLength(16))
      .registerField("age", &Pet::age)
      .registerField("tag", &Pet::tags, anch::val::maxItems(8))
      .registerField("score", &Pet::scores, anch::xml::wrapped("scores"))
      .registerField("price", &Pet::price)
      .registerField("attributes", &Pet::attributes)
      .registerField("note", &Pet::note, anch::xml::ns("urn:n"), anch::xml::collapse)
      .registerField("vaccinated", &Pet::vaccinated)
      .registerField("parent", &Pet::parent)
      ;
  }
};

template<>
struct anch::xml::Element<Pet> {
  static constexpr std::string_view name = "pet";
  static constexpr std::string_view ns = "urn:p";
};

namespace {

  const anch::xml::xsd::Validator&
  validator() {
    static const anch::xml::xsd::Validator instance(anch::xml::xsd::generate<Pet>().schemas);
    return instance;
  }

  void
  valid(const std::string& document, const anch::xml::MappingOptions& options, const char* what) {
    try {
      validator().validate(document, options);
    } catch(const anch::xml::MappingError& error) {
      std::cerr << what << " is not valid: " << error.what() << std::endl;
      std::abort();
    }
  }

}

extern "C" int
LLVMFuzzerTestOneInput(const uint8_t* data, std::size_t size) {
  const std::string content(reinterpret_cast<const char*>(data), size);
  anch::xml::MappingOptions options;
  options.max_depth = 64;
  bool validated = true;
  try {
    validator().validate(content, options);
  } catch(const anch::xml::MappingError&) {
    validated = false;
  }
  Pet pet;
  try {
    std::istringstream input(content);
    anch::xml::deserialize(pet, input, options);
  } catch(const anch::xml::MappingError&) {
    return 0; // invalid document or objects
  }
  if(!validated) {
    valid(content, options, "read document");
  }
  valid(anch::xml::serialize(pet, options), options, "written document");
  return 0;
}

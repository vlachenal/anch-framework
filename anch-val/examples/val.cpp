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
// anch-val documentation examples (anch-val.dox)
#include "val/constraints.hpp"
#include "val/regex.hpp"
#include "val/validation.hpp"

#include <chrono>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

//! [context]
// Context of a format which checks constraints while it reads values: the first violation raises its error
struct ReadContext {
  std::string path;
};

template<>
struct anch::val::CheckContext<ReadContext> {
  static bool
  enabled(const ReadContext&) {
    return true; // format option
  }

  static void
  violation(ReadContext& context, const std::string& message) {
    throw std::invalid_argument(context.path + ": " + message);
  }

  template<typename F>
  static void
  item(ReadContext& context, std::string_view key, F&& check) {
    const std::size_t size = context.path.size();
    context.path += "/" + std::string(key);
    check();
    context.path.resize(size);
  }

  template<typename F>
  static void
  item(ReadContext& context, std::size_t index, F&& check) {
    const std::size_t size = context.path.size();
    context.path += "/" + std::to_string(index);
    check();
    context.path.resize(size);
  }
};
//! [context]

//! [mapping]
struct Pet {
  std::string name;
  std::vector<std::string> tags;
};

// Description shared by formats (anch-utils): constraints are anch-val ones
template<>
struct anch::Mapping<Pet> {
  static void
  registerObject(anch::ObjectMapper<Pet> auto& mapper) {
    mapper
      .registerField("name", &Pet::name, anch::val::required, anch::val::minLength(1))
      .registerField("tags", &Pet::tags, anch::val::items(anch::val::minLength(1)));
  }
};
//! [mapping]

int
main() {
  //! [check]
  // A constraint is a value: check(value, message) ; its parameters are public (schema generators)
  const anch::val::MinLength minLength = anch::val::minLength(1);
  std::string message;
  if(!minLength.check(std::string(""), message)) {
    std::cout << message << " (minLength " << minLength.value << ')' << std::endl; // Length 0 is lower than minLength 1
  }
  //! [check]

  //! [validation]
  // Validation context: every violation is collected with its path (JSON Pointer)
  anch::val::ValidationContext validation;
  const std::vector<std::string> tags{"dog", "", "brown"};
  anch::val::detail::checkConstraints(tags, validation, anch::val::maxItems(2), anch::val::items(anch::val::minLength(1)));
  for(const anch::val::Violation& violation : validation.violations()) {
    std::cout << '\'' << violation.path << "': " << violation.message << std::endl;
  }
  // '': Item count 3 is greater than maxItems 2
  // '/1': Length 0 is lower than minLength 1
  //! [validation]

  //! [format]
  ReadContext context;
  try {
    anch::val::detail::checkConstraints(tags, context, anch::val::items(anch::val::minLength(1)));
  } catch(const std::invalid_argument& error) {
    std::cout << error.what() << std::endl; // /1: Length 0 is lower than minLength 1
  }
  //! [format]
  //! [validate]
  // Every violation of a described object, without serialization
  const std::vector<Pet> pets{{"Rex", {"dog"}}, {"", {"cat", ""}}};
  for(const anch::val::Violation& violation : anch::val::validate(pets)) {
    std::cout << violation.path << ": " << violation.message << std::endl;
  }
  // /1/name: Length 0 is lower than minLength 1
  // /1/tags/1: Length 0 is lower than minLength 1
  //! [validate]

  //! [xsd]
  // XSD facets: whole value patterns, exact length, digits of decimals
  anch::val::ValidationContext xsd;
  anch::val::detail::checkConstraints(std::string("75001"), xsd, anch::val::xsdPattern("\\d{5}"), anch::val::length(5));
  anch::val::detail::checkConstraints(19.999, xsd, anch::val::totalDigits(4), anch::val::fractionDigits(2));
  for(const anch::val::Violation& violation : xsd.violations()) {
    std::cout << violation.message << std::endl;
  }
  // Value 19.999 has 5 digits, more than totalDigits 4
  // Value 19.999 has 3 fraction digits, more than fractionDigits 2
  //! [xsd]

  //! [regex]
  // The pattern is searched: ^ and $ are needed to match the whole text
  const anch::val::Regex name("^[A-ZÀ-Ý][a-zà-ÿ]+(?:-[A-ZÀ-Ý][a-zà-ÿ]+)?$");
  std::cout << std::boolalpha << name.search("Zoé") << ' ' << name.search("Jean-Zoé") << ' ' << name.search("zoé") << std::endl;
  // true true false

  // Untrusted pattern and text: the search is stopped after 100 ms
  try {
    const anch::val::Regex pattern("^(a+)+$");
    const std::string text = std::string(100'000, 'a') + '!';
    const std::optional<bool> found = pattern.search(text, std::chrono::steady_clock::now() + std::chrono::milliseconds(100));
    std::cout << (found ? *found ? "found" : "not found" : "stopped") << std::endl; // not found
    const anch::val::Regex refused("^(a)\\1$");
  } catch(const std::invalid_argument& error) {
    std::cout << error.what() << std::endl; // Pattern '^(a)\1$': back references are not supported (character 5)
  }
  //! [regex]
  return (validation.violations().size() == 2 && xsd.violations().size() == 2 && anch::val::validate(pets).size() == 2
	  && name.search("Zoé") && !name.search("zoé")) ? 0 : 1;
}

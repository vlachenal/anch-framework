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
#include "oas/detail/validation/keywords.hpp"

using anch::json::Field;
using anch::json::Value;
using anch::oas::detail::validation::Keyword;
using anch::oas::detail::validation::KEYWORDS;
using anch::oas::detail::validation::Keywords;


namespace {

  // Types of the values: one bit by type +
  constexpr uint8_t BOOLEAN = 1;
  constexpr uint8_t NUMBER = 2;
  constexpr uint8_t STRING = 4;
  constexpr uint8_t ARRAY = 8;
  constexpr uint8_t OBJECT = 16;
  constexpr uint8_t SCHEMA = BOOLEAN | OBJECT;
  constexpr uint8_t ANY = 0xFF;
  // Types of the values: one bit by type -

  /*!
   * \brief Description of a keyword
   */
  struct Definition {
    /*! Keyword */
    Keyword keyword;

    /*! Name in the schemas */
    std::string_view name;

    /*! Types which are expected (several bits) */
    uint8_t types;
  };

  /*! Keywords, in the order of their enumeration */
  constexpr std::array<Definition, KEYWORDS> DEFINITIONS = {{
      {Keyword::REF, "$ref", STRING},
      {Keyword::DYNAMIC_REF, "$dynamicRef", STRING},
      {Keyword::TYPE, "type", STRING | ARRAY},
      {Keyword::NULLABLE, "nullable", BOOLEAN},
      {Keyword::X_NULLABLE, "x-nullable", BOOLEAN},
      {Keyword::ENUM, "enum", ARRAY},
      {Keyword::CONST, "const", ANY},
      {Keyword::MIN_LENGTH, "minLength", NUMBER},
      {Keyword::MAX_LENGTH, "maxLength", NUMBER},
      {Keyword::PATTERN, "pattern", STRING},
      {Keyword::FORMAT, "format", STRING},
      {Keyword::MINIMUM, "minimum", NUMBER},
      {Keyword::MAXIMUM, "maximum", NUMBER},
      {Keyword::EXCLUSIVE_MINIMUM, "exclusiveMinimum", NUMBER | BOOLEAN},
      {Keyword::EXCLUSIVE_MAXIMUM, "exclusiveMaximum", NUMBER | BOOLEAN},
      {Keyword::MULTIPLE_OF, "multipleOf", NUMBER},
      {Keyword::MIN_ITEMS, "minItems", NUMBER},
      {Keyword::MAX_ITEMS, "maxItems", NUMBER},
      {Keyword::UNIQUE_ITEMS, "uniqueItems", BOOLEAN},
      {Keyword::PREFIX_ITEMS, "prefixItems", ARRAY},
      {Keyword::ITEMS, "items", SCHEMA},
      {Keyword::CONTAINS, "contains", SCHEMA},
      {Keyword::MIN_CONTAINS, "minContains", NUMBER},
      {Keyword::MAX_CONTAINS, "maxContains", NUMBER},
      {Keyword::UNEVALUATED_ITEMS, "unevaluatedItems", SCHEMA},
      {Keyword::MIN_PROPERTIES, "minProperties", NUMBER},
      {Keyword::MAX_PROPERTIES, "maxProperties", NUMBER},
      {Keyword::REQUIRED, "required", ARRAY},
      {Keyword::PROPERTIES, "properties", OBJECT},
      {Keyword::PATTERN_PROPERTIES, "patternProperties", OBJECT},
      {Keyword::ADDITIONAL_PROPERTIES, "additionalProperties", SCHEMA},
      {Keyword::PROPERTY_NAMES, "propertyNames", SCHEMA},
      {Keyword::DEPENDENT_REQUIRED, "dependentRequired", OBJECT},
      {Keyword::DEPENDENT_SCHEMAS, "dependentSchemas", OBJECT},
      {Keyword::UNEVALUATED_PROPERTIES, "unevaluatedProperties", SCHEMA},
      {Keyword::ALL_OF, "allOf", ARRAY},
      {Keyword::ANY_OF, "anyOf", ARRAY},
      {Keyword::ONE_OF, "oneOf", ARRAY},
      {Keyword::DISCRIMINATOR, "discriminator", OBJECT | STRING}, // STRING: Swagger 2.0
      {Keyword::NOT, "not", SCHEMA},
      {Keyword::IF, "if", SCHEMA},
      {Keyword::THEN, "then", SCHEMA},
      {Keyword::ELSE, "else", SCHEMA}
    }};

  static_assert([]() {
    for(std::size_t i = 0 ; i < KEYWORDS ; ++i) {
      if(static_cast<std::size_t>(DEFINITIONS[i].keyword) != i) {
	return false;
      }
    }
    return true;
  }(), "The keywords have to be in the order of their enumeration");

  /*!
   * \brief Search of a keyword by its name
   *
   * Hash table built by the compiler: it is the most frequent operation of a validation (3 ns, 10 ns with
   * \c std::unordered_map ).
   */
  class Names {

    // Attributes +
  private:
    /*! Number of slots */
    static constexpr std::size_t SLOTS = 128;

    /*! Position of the keywords, from \c 1 ; \c 0 : free slot */
    std::array<uint8_t, SLOTS> _slots;
    // Attributes -

    // Constructors +
  public:
    /*! \ref Names constructor */
    consteval
    Names(): _slots() {
      for(std::size_t i = 0 ; i < KEYWORDS ; ++i) {
	std::size_t slot = first(DEFINITIONS[i].name);
	while(_slots[slot] != 0) {
	  slot = (slot + 1) % SLOTS;
	}
	_slots[slot] = static_cast<uint8_t>(i + 1);
      }
    }
    // Constructors -

    // Methods +
  public:
    /*!
     * Find a keyword
     *
     * \param name the name
     *
     * \return the keyword, \c nullptr for another name
     */
    const Definition*
    find(std::string_view name) const noexcept {
      if(name.empty()) {
	return nullptr;
      }
      for(std::size_t slot = first(name) ; _slots[slot] != 0 ; slot = (slot + 1) % SLOTS) {
	const Definition& definition = DEFINITIONS[_slots[slot] - 1U];
	if(definition.name == name) {
	  return &definition;
	}
      }
      return nullptr;
    }

  private:
    /*! First slot of a name */
    static constexpr std::size_t
    first(std::string_view name) noexcept {
      return (static_cast<unsigned char>(name.front()) + static_cast<unsigned char>(name.back()) * 5U + name.size() * 11U) % SLOTS;
    }
    // Methods -

  };

  /*! Names of the keywords */
  constexpr Names NAMES;

  /*! Type of a value: no bit for \c null */
  uint8_t
  typeOf(const Value& value) noexcept {
    if(value.text() != nullptr) {
      return STRING;
    }
    if(value.object() != nullptr) {
      return OBJECT;
    }
    if(value.array() != nullptr) {
      return ARRAY;
    }
    if(value.boolean() != nullptr) {
      return BOOLEAN;
    }
    return (value.number() != nullptr) ? NUMBER : 0;
  }

}

std::string_view
anch::oas::detail::validation::nameOf(Keyword keyword) noexcept {
  return DEFINITIONS[static_cast<std::size_t>(keyword)].name;
}

Keywords::Keywords(const anch::json::Object& schema) noexcept: _values(), _malformed(false) {
  for(const Field& field : schema.fields()) {
    const Definition* const definition = NAMES.find(field.name);
    if(definition == nullptr) {
      continue;
    }
    if(definition->types == ANY || (definition->types & typeOf(field.value)) != 0) {
      _values[static_cast<std::size_t>(definition->keyword)] = &field.value;
    } else {
      _malformed = true;
    }
  }
}

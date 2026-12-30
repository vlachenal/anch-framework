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
#include "oas/detail/validation/values.hpp"

#include <algorithm>
#include <array>
#include <functional>

using anch::json::Array;
using anch::json::Field;
using anch::json::Number;
using anch::json::Object;
using anch::json::Value;


namespace anch::oas::detail::validation {

  bool
  equal(const Value& left, const Value& right, Work& work) {
    work.add();
    if(const std::string* const text = left.text()) {
      const std::string* const other = right.text();
      if(other == nullptr || other->size() != text->size()) {
	return false;
      }
      work.read(*text);
      return *text == *other;
    }
    if(const Number* const number = left.number()) {
      const Number* const other = right.number();
      if(other == nullptr) {
	return false;
      }
      work.read(number->text());
      work.read(other->text());
      return *number == *other;
    }
    if(const Array* const items = left.array()) {
      const Array* const others = right.array();
      return others != nullptr && std::ranges::equal(*items, *others, [&work](const Value& item, const Value& other) {
	return equal(item, other, work);
      });
    }
    if(const Object* const object = left.object()) {
      const Object* const other = right.object();
      return other != nullptr && object->fields().size() == other->fields().size()
	&& std::ranges::all_of(object->fields(), [other, &work](const Field& field) {
	  const Value* const value = other->find(field.name);
	  return value != nullptr && equal(field.value, *value, work);
	});
    }
    if(const bool* const boolean = left.boolean()) {
      return right.boolean() != nullptr && *right.boolean() == *boolean;
    }
    return right.isNull();
  }

  std::size_t
  hash(const Value& value, Work& work) {
    constexpr std::size_t PRIME = 1'000'003;
    const std::hash<std::string_view> text;
    work.add();
    if(value.text() != nullptr) {
      work.read(*value.text());
      return text(*value.text());
    }
    if(value.number() != nullptr) {
      work.read(value.number()->text());
      return value.number()->hash();
    }
    if(value.array() != nullptr) {
      std::size_t res = 1;
      for(const Value& item : *value.array()) {
	res = res * PRIME + hash(item, work);
      }
      return res;
    }
    if(value.object() != nullptr) {
      std::size_t res = 2;
      for(const Field& field : value.object()->fields()) { // same result whatever the order of the fields
	work.read(field.name);
	res += (text(field.name) * PRIME) ^ hash(field.value, work);
      }
      return res;
    }
    return value.isNull() ? 3 : *value.boolean() ? 4 : 5;
  }

  std::string_view
  typeOf(const Value& value) noexcept {
    if(value.text() != nullptr) {
      return "string";
    }
    if(value.object() != nullptr) {
      return "object";
    }
    if(value.array() != nullptr) {
      return "array";
    }
    if(value.number() != nullptr) {
      return value.number()->isInteger() ? "integer" : "number";
    }
    return value.isNull() ? "null" : "boolean";
  }

  std::optional<bool>
  isType(std::string_view type, std::string_view name) noexcept {
    static constexpr std::array<std::string_view, 7> NAMES = {"string", "object", "array", "integer", "number", "boolean", "null"};
    if(name == type || (name == "number" && type == "integer")) {
      return true;
    }
    return (std::ranges::find(NAMES, name) != NAMES.end()) ? std::optional(false) : std::nullopt;
  }

  std::string
  shorten(std::string_view text, std::size_t max) {
    constexpr std::string_view END = "...";
    if(text.size() <= max) {
      return std::string(text);
    }
    std::size_t size = max - END.size();
    while(size > 0 && (static_cast<unsigned char>(text[size]) & 0xC0U) == 0x80U) { // middle of a character
      --size;
    }
    return std::string(text.substr(0, size)).append(END);
  }

  std::string
  describe(const Value& value) {
    if(value.array() != nullptr) {
      return value.array()->empty() ? "[]" : "[...]";
    }
    if(value.object() != nullptr) {
      return value.object()->fields().empty() ? "{}" : "{...}";
    }
    if(value.text() != nullptr) {
      return anch::json::serialize(Value(shorten(*value.text())));
    }
    return (value.number() != nullptr) ? shorten(value.number()->text()) : anch::json::serialize(value);
  }

}  // anch::oas::detail::validation

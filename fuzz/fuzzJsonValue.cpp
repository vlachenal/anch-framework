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
/*
 * JSON value fuzzer: a document is accepted or refused as by the reader of unknown fields, and it is refused when it
 * contains a '\0' character ; the value is written then read again to the same value, with and without indentation ; its
 * fields and its items are found by their name, their index and their JSON Pointer ; numbers have the order of their
 * floating point values, and their conversion to an integer is exact.
 */
#include "json/lexer.hpp"
#include "json/mappingError.hpp"
#include "json/value.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

  using anch::json::Array;
  using anch::json::ErrorCode;
  using anch::json::Field;
  using anch::json::MappingError;
  using anch::json::MappingOptions;
  using anch::json::Number;
  using anch::json::Object;
  using anch::json::Value;

  void
  check(bool valid) {
    if(!valid) {
      std::abort();
    }
  }

  /*! Error of the reader of unknown fields */
  std::optional<ErrorCode>
  unknownError(const std::string& json, const MappingOptions& options) {
    try {
      std::istringstream input(json);
      anch::json::ReaderContext context(input, options);
      anch::json::lexUnknown(context);
      anch::json::lexEnd(context);
    } catch(const MappingError& error) {
      return error.getErrorCode();
    }
    return std::nullopt;
  }

  /*! Written value, read again */
  Value
  readAgain(const Value& value, MappingOptions options) {
    options.deserialize_max_discard_char = (options.prettify_nbs == 0) ? 0 : -1;
    try {
      return anch::json::parse(anch::json::serialize(value, options), options);
    } catch(const MappingError&) {
      std::abort(); // a written value can be read
    }
  }

  /*! Check an object whose fields are removed then set again: same object, in another order */
  void
  checkChanges(const Object& object) {
    constexpr std::size_t MAX = 20;
    Object changed = object;
    for(std::size_t i = 0 ; i < std::min(MAX, object.fields().size()) ; ++i) {
      const Field& field = object.fields()[i];
      check(changed.remove(field.name) && changed.find(field.name) == nullptr && changed != object);
      changed.set(field.name, field.value);
      check(changed == object);
    }
  }

  /*!
   * Check the access to a value and to its content
   *
   * \param root the document
   * \param value the value
   * \param pointer the JSON Pointer of the value
   * \param numbers the numbers of the document, to complete
   */
  void
  checkAccess(const Value& root, const Value& value, const std::string& pointer, std::vector<Number>& numbers) {
    check(root.resolve(pointer) == &value);
    if(const Number* const number = value.number()) {
      numbers.push_back(*number);
    }
    if(const Array* const items = value.array()) {
      for(std::size_t i = 0 ; i < items->size() ; ++i) {
	check(value.find(i) == &(*items)[i]);
	checkAccess(root, (*items)[i], pointer + '/' + std::to_string(i), numbers);
      }
      check(value.find(items->size()) == nullptr);
    }
    if(const Object* const object = value.object()) {
      checkChanges(*object);
      for(const Field& field : object->fields()) {
	check(value.find(field.name) == &field.value);
	std::string token = "/";
	for(const char c : field.name) {
	  token += (c == '~') ? "~0" : (c == '/') ? "~1" : std::string(1, c);
	}
	checkAccess(root, field.value, pointer + token, numbers);
      }
    }
  }

  /*! Nearest floating point number, infinite when it is out of range */
  double
  nearest(const Number& number) {
    const double infinity = std::numeric_limits<double>::infinity();
    return number.to<double>().value_or(number.text().starts_with('-') ? -infinity : infinity);
  }

  template<typename N>
  void
  checkInteger(const Number& number) {
    if(const std::optional<N> integer = number.to<N>()) {
      check(number.isInteger() && number == *integer);
    } else {
      check(!number.isInteger() || number < std::numeric_limits<N>::min() || number > std::numeric_limits<N>::max());
    }
  }

  void
  checkNumbers(const std::vector<Number>& numbers) {
    constexpr std::size_t MAX = 50;
    for(std::size_t i = 0 ; i < std::min(MAX, numbers.size()) ; ++i) {
      const Number& left = numbers[i];
      checkInteger<int64_t>(left);
      checkInteger<uint64_t>(left);
      checkInteger<int8_t>(left);
      check(left == left && Number(left.text()) == left);
      for(std::size_t j = 0 ; j < i ; ++j) {
	const Number& right = numbers[j];
	const std::weak_ordering order = left <=> right;
	check((order == 0) == (left == right) && (right <=> left) == (0 <=> order));
	check(order > 0 || nearest(left) <= nearest(right));
	check(order < 0 || nearest(left) >= nearest(right));
      }
    }
  }

}

extern "C" int
LLVMFuzzerTestOneInput(const uint8_t* data, std::size_t size) {
  if(size == 0) {
    return 0;
  }
  // First byte: options ; others: document
  const uint8_t control = data[0];
  MappingOptions options;
  options.buffer_size = 1 + (control & 0x3F);
  options.deserialize_max_discard_char = (control & 0x40) != 0 ? -1 : 0;
  options.deserialize_replace_lone_surrogates = (control & 0x80) != 0;
  options.max_depth = 64;
  const std::string json(reinterpret_cast<const char*>(data) + 1, size - 1);
  const std::optional<ErrorCode> error = unknownError(json, options);
  Value value;
  try {
    value = anch::json::parse(json, options);
  } catch(const MappingError& invalid) {
    check(error == invalid.getErrorCode());
    return 0;
  }
  check(!error && !json.contains('\0'));
  check(readAgain(value, {}) == value);
  check(readAgain(value, {.prettify_nbs = 3}) == value);
  const Value copy = value;
  check(copy == value && anch::json::serialize(copy) == anch::json::serialize(value));
  std::vector<Number> numbers;
  checkAccess(copy, copy, "", numbers);
  checkNumbers(numbers);
  return 0;
}

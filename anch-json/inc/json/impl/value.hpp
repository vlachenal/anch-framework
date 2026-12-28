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
#pragma once

#include <charconv>
#include <cmath>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace anch::json {

  // Number +
  template<anch::val::Number N>
  Number::Number(N value): _text() {
    if constexpr (std::floating_point<N>) {
      if(!std::isfinite(value)) {
	throw std::invalid_argument("Infinite values and NaN are not JSON numbers");
      }
    }
    char buffer[64]; // enough for any integer or shortest floating point representation
    const std::to_chars_result res = std::to_chars(buffer, buffer + sizeof(buffer), value);
    _text.assign(buffer, res.ptr);
  }

  inline
  const std::string&
  Number::text() const noexcept {
    return _text;
  }

  template<anch::val::Number N>
  std::optional<N>
  Number::to() const {
    const auto convert = [](const std::string& text) -> std::optional<N> {
      const char* const end = text.data() + text.size();
      N value{};
      const std::from_chars_result res = std::from_chars(text.data(), end, value);
      return (res.ec == std::errc() && res.ptr == end) ? std::optional<N>(value) : std::nullopt;
    };
    if(const std::optional<N> value = convert(_text)) {
      return value;
    }
    if constexpr (std::floating_point<N>) { // out of range: too great, or too small (nearest value: 0)
      return (*this < Number(1) && *this > Number(-1)) ? std::optional<N>(N{}) : std::nullopt;
    } else { // out of range, or integer which is not written as the ones of C++ ( 1.0 , 1e3 , -0 )
      return convert(integer());
    }
  }
  // Number -

  // Object +
  inline
  const std::vector<anch::json::Field>&
  Object::fields() const noexcept {
    return _fields;
  }

  inline
  anch::json::Value*
  Object::find(std::string_view name) noexcept {
    return const_cast<anch::json::Value*>(std::as_const(*this).find(name));
  }

  inline
  Object&
  Object::operator=(Object other) noexcept {
    _fields = std::move(other._fields);
    _index = std::move(other._index);
    return *this;
  }
  // Object -

  // Value +
  inline
  Value::Value(std::nullptr_t) noexcept: _content() {
    // Nothing to do
  }

  template<std::same_as<bool> B>
  inline
  Value::Value(B value) noexcept: _content(std::in_place_type<bool>, value) {
    // Nothing to do
  }

  template<anch::val::Number N>
  inline
  Value::Value(N value): _content(std::in_place_type<anch::json::Number>, value) {
    // Nothing to do
  }

  inline
  Value::Value(anch::json::Number value) noexcept: _content(std::move(value)) {
    // Nothing to do
  }

  inline
  Value::Value(std::string value) noexcept: _content(std::move(value)) {
    // Nothing to do
  }

  inline
  Value::Value(std::string_view value): _content(std::in_place_type<std::string>, value) {
    // Nothing to do
  }

  inline
  Value::Value(const char* value): _content(std::in_place_type<std::string>, value) {
    // Nothing to do
  }

  inline
  Value::Value(anch::json::Array value) noexcept: _content(std::move(value)) {
    // Nothing to do
  }

  inline
  Value::Value(anch::json::Object value) noexcept: _content(std::move(value)) {
    // Nothing to do
  }

  inline
  bool
  Value::isNull() const noexcept {
    return std::holds_alternative<std::monostate>(_content);
  }

  inline
  const bool*
  Value::boolean() const noexcept {
    return std::get_if<bool>(&_content);
  }

  inline
  const anch::json::Number*
  Value::number() const noexcept {
    return std::get_if<anch::json::Number>(&_content);
  }

  inline
  const std::string*
  Value::text() const noexcept {
    return std::get_if<std::string>(&_content);
  }

  inline
  const anch::json::Array*
  Value::array() const noexcept {
    return std::get_if<anch::json::Array>(&_content);
  }

  inline
  anch::json::Array*
  Value::array() noexcept {
    return std::get_if<anch::json::Array>(&_content);
  }

  inline
  const anch::json::Object*
  Value::object() const noexcept {
    return std::get_if<anch::json::Object>(&_content);
  }

  inline
  anch::json::Object*
  Value::object() noexcept {
    return std::get_if<anch::json::Object>(&_content);
  }

  inline
  const Value*
  Value::find(std::string_view name) const noexcept {
    const anch::json::Object* const fields = object();
    return (fields != nullptr) ? fields->find(name) : nullptr;
  }

  inline
  Value*
  Value::find(std::string_view name) noexcept {
    return const_cast<Value*>(std::as_const(*this).find(name));
  }

  inline
  const Value*
  Value::find(std::size_t index) const noexcept {
    const anch::json::Array* const items = array();
    return (items != nullptr && index < items->size()) ? &(*items)[index] : nullptr;
  }

  inline
  Value*
  Value::find(std::size_t index) noexcept {
    return const_cast<Value*>(std::as_const(*this).find(index));
  }

  inline
  Value*
  Value::resolve(std::string_view pointer) {
    return const_cast<Value*>(std::as_const(*this).resolve(pointer));
  }

  inline
  Value&
  Value::operator=(Value other) noexcept {
    _content = std::move(other._content);
    return *this;
  }
  // Value -

}  // anch::json

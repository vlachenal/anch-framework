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
#include "json/value.hpp"

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <optional>
#include <ranges>
#include <span>
#include <spanstream>
#include <utility>

#include "json/json.hpp"

#include "json/detail/pointer.hpp"

using anch::json::Array;
using anch::json::Field;
using anch::json::Object;
using anch::json::Value;


namespace {

  /*! Number of fields which are searched one after the other: an index is not faster */
  constexpr std::size_t MAX_LINEAR = 16;

  using Positions = std::vector<std::size_t>;

  /*!
   * Sort fields by name
   *
   * \param fields the fields
   *
   * \return the positions of the fields, those of a repeated name in the order of the document
   */
  Positions
  sortFields(const std::vector<Field>& fields) {
    Positions positions(fields.size());
    std::iota(positions.begin(), positions.end(), std::size_t(0));
    std::ranges::stable_sort(positions, {}, [&fields](std::size_t i) -> std::string_view { return fields[i].name; });
    return positions;
  }

  /*!
   * Find the first position whose field has a name greater than or equal to a name
   *
   * \param fields the fields
   * \param positions the positions sorted by name
   * \param name the name
   *
   * \return the iterator on the position
   */
  Positions::const_iterator
  findName(const std::vector<Field>& fields, const Positions& positions, std::string_view name) noexcept {
    return std::ranges::lower_bound(positions, name, {}, [&fields](std::size_t i) -> std::string_view { return fields[i].name; });
  }

  /*!
   * Remove the repeated names of a few fields: the last value is kept, at the first place
   *
   * \param fields the fields
   */
  void
  removeRepeated(std::vector<Field>& fields) {
    auto field = fields.begin();
    while(field != fields.end()) {
      const auto first = std::ranges::find(fields.begin(), field, field->name, &Field::name);
      if(first == field) {
	++field;
      } else {
	first->value = std::move(field->value);
	field = fields.erase(field);
      }
    }
  }

  /*!
   * Remove the repeated names of many fields: the last value is kept, at the first place
   *
   * \param fields the fields
   * \param positions the positions sorted by name
   *
   * \return \c true when fields have been removed: the positions are not valid any more
   */
  bool
  removeRepeated(std::vector<Field>& fields, const Positions& positions) {
    std::vector<bool> removed;
    std::size_t first = positions.front();
    for(const std::size_t position : positions | std::views::drop(1)) {
      if(fields[position].name != fields[first].name) {
	first = position;
	continue;
      }
      fields[first].value = std::move(fields[position].value);
      removed.resize(fields.size());
      removed[position] = true;
    }
    if(removed.empty()) {
      return false;
    }
    std::vector<Field> kept;
    for(std::size_t i = 0 ; i < fields.size() ; ++i) {
      if(!removed[i]) {
	kept.push_back(std::move(fields[i]));
      }
    }
    fields = std::move(kept);
    return true;
  }

}

// Object +
// Constructors +
Object::Object(std::vector<Field> fields): _fields(std::move(fields)), _index() {
  if(_fields.size() <= MAX_LINEAR) {
    removeRepeated(_fields);
    return;
  }
  Positions positions = sortFields(_fields);
  if(removeRepeated(_fields, positions)) {
    positions = sortFields(_fields);
  }
  if(_fields.size() > MAX_LINEAR) {
    _index = std::make_unique<Positions>(std::move(positions));
  }
}

Object::Object(std::initializer_list<Field> fields): Object(std::vector<Field>(fields)) {
  // Nothing to do
}

Object::Object(const Object& other):
  _fields(other._fields), _index(other._index ? std::make_unique<Positions>(*other._index) : nullptr) {
  // Nothing to do
}
// Constructors -

// Accessors +
const Value*
Object::find(std::string_view name) const noexcept {
  const std::size_t i = position(name);
  return (i < _fields.size()) ? &_fields[i].value : nullptr;
}
// Accessors -

// Methods +
std::size_t
Object::position(std::string_view name) const noexcept {
  if(!_index) {
    return static_cast<std::size_t>(std::ranges::find(_fields, name, &Field::name) - _fields.begin());
  }
  const auto found = findName(_fields, *_index, name);
  return (found != _index->end() && _fields[*found].name == name) ? *found : _fields.size();
}

Object&
Object::set(std::string_view name, Value value) {
  if(Value* const current = find(name)) {
    *current = std::move(value);
    return *this;
  }
  // The object has no index until the end: it is still valid if there is not enough memory
  std::unique_ptr<Positions> index = std::move(_index);
  _fields.push_back(Field{std::string(name), std::move(value)});
  if(index) { // the name parameter can be a text of this object, which has been moved
    index->insert(findName(_fields, *index, _fields.back().name), _fields.size() - 1);
  } else if(_fields.size() > MAX_LINEAR) {
    index = std::make_unique<Positions>(sortFields(_fields));
  }
  _index = std::move(index);
  return *this;
}

bool
Object::remove(std::string_view name) {
  const std::size_t removed = position(name);
  if(removed == _fields.size()) {
    return false;
  }
  _fields.erase(_fields.begin() + static_cast<std::ptrdiff_t>(removed));
  if(_fields.size() <= MAX_LINEAR) {
    _index.reset();
  } else if(_index) {
    std::erase(*_index, removed);
    for(std::size_t& position : *_index) {
      if(position > removed) {
	--position;
      }
    }
  }
  return true;
}

bool
Object::operator==(const Object& other) const {
  return _fields.size() == other._fields.size() && std::ranges::all_of(_fields, [&other](const Field& field) {
    const Value* const value = other.find(field.name);
    return value != nullptr && *value == field.value;
  });
}
// Methods -
// Object -

// Value +
// Accessors +
const Value*
Value::resolve(std::string_view pointer) const {
  const Value* value = this;
  while(value != nullptr && !pointer.empty()) {
    if(pointer.front() != '/') {
      return nullptr;
    }
    pointer.remove_prefix(1);
    const std::string_view token = pointer.substr(0, pointer.find('/'));
    pointer.remove_prefix(token.size());
    if(value->array() != nullptr) {
      const std::optional<std::size_t> index = anch::json::detail::readIndex(token);
      value = index ? value->find(*index) : nullptr;
    } else if(!token.contains('~')) { // most of the names: nothing to decode
      value = value->find(token);
    } else {
      const std::optional<std::string> name = anch::json::detail::readField(token);
      value = name ? value->find(*name) : nullptr;
    }
  }
  return value;
}
// Accessors -

// Methods +
bool
Value::operator==(const Value& other) const {
  return _content == other._content;
}
// Methods -
// Value -

// Functions +
Value
anch::json::parse(std::istream& input, const anch::json::MappingOptions& options) {
  return anch::json::deserialize<Value>(input, options);
}

Value
anch::json::parse(std::string_view input, const anch::json::MappingOptions& options) {
  std::ispanstream stream(std::span<const char>(input.data(), input.size()));
  return anch::json::parse(stream, options);
}

void
anch::json::serialize(const Value& value, std::ostream& out, const anch::json::MappingOptions& options) {
  anch::json::serialize<Value>(value, out, options);
}

std::string
anch::json::serialize(const Value& value, const anch::json::MappingOptions& options) {
  return anch::json::serialize<Value>(value, options);
}
// Functions -

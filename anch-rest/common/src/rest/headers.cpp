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
#include "rest/headers.hpp"

#include <algorithm>

using anch::rest::CaseInsensitiveLess;
using anch::rest::Headers;

namespace {

  /*! Fields reserved by the first add: requests have less than 10 headers in most cases */
  constexpr std::size_t FIRST_CAPACITY = 8;

  constexpr char
  lower(char c) noexcept {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
  }

  /*! Compare names ignoring case: internal function inlined in lookups (an exported function can be interposed) */
  bool
  sameName(std::string_view left, std::string_view right) noexcept {
    if(left.size() != right.size()) {
      return false;
    }
    for(std::size_t i = 0 ; i < left.size() ; ++i) {
      if(left[i] != right[i] && lower(left[i]) != lower(right[i])) {
	return false;
      }
    }
    return true;
  }

  /*! Field name predicate */
  auto
  named(std::string_view name) noexcept {
    return [name](const Headers::Field& field) noexcept { return sameName(field.name, name); };
  }

}

bool
CaseInsensitiveLess::operator()(std::string_view left, std::string_view right) const noexcept {
  return std::lexicographical_compare(left.begin(), left.end(), right.begin(), right.end(),
				      [](char l, char r) { return lower(l) < lower(r); });
}

bool
anch::rest::equalsIgnoreCase(std::string_view left, std::string_view right) noexcept {
  return sameName(left, right);
}

void
Headers::add(std::string_view name, std::string_view value) {
  if(_fields.capacity() == 0) {
    _fields.reserve(FIRST_CAPACITY);
  }
  _fields.push_back(Field{std::string(name), std::string(value)});
}

void
Headers::set(std::string_view name, std::string_view value) {
  auto first = std::ranges::find_if(_fields, named(name));
  if(first == _fields.end()) {
    add(name, value);
    return;
  }
  first->value = value;
  // Other fields are compared with the first one, which is not moved (name can be a view on a moved field)
  _fields.erase(std::remove_if(first + 1, _fields.end(), named(first->name)), _fields.end());
}

bool
Headers::remove(std::string_view name) {
  auto first = std::ranges::find_if(_fields, named(name));
  if(first == _fields.end()) {
    return false;
  }
  // Other fields are compared with the first one, which is not moved (name can be a view on a moved field)
  _fields.erase(std::remove_if(first + 1, _fields.end(), named(first->name)), _fields.end());
  _fields.erase(first);
  return true;
}

bool
Headers::has(std::string_view name) const noexcept {
  return std::ranges::any_of(_fields, named(name));
}

std::optional<std::string_view>
Headers::get(std::string_view name) const noexcept {
  auto iter = std::ranges::find_if(_fields, named(name));
  if(iter == _fields.end()) {
    return std::nullopt;
  }
  return std::string_view(iter->value);
}

std::vector<std::string_view>
Headers::getAll(std::string_view name) const {
  std::vector<std::string_view> values;
  for(const Field& field : _fields) {
    if(sameName(field.name, name)) {
      values.emplace_back(field.value);
    }
  }
  return values;
}

std::size_t
Headers::count(std::string_view name) const noexcept {
  return static_cast<std::size_t>(std::ranges::count_if(_fields, named(name)));
}

std::optional<std::string>
Headers::format(std::string_view name) const {
  std::optional<std::string> res;
  for(const Field& field : _fields) {
    if(!sameName(field.name, name)) {
      continue;
    }
    if(!res) {
      res.emplace(field.value);
      continue;
    }
    if(!res->empty()) {
      *res += ", ";
    }
    *res += field.value;
  }
  return res;
}

void
Headers::reserve(std::size_t count) {
  _fields.reserve(count);
}

std::size_t
Headers::size() const noexcept {
  return _fields.size();
}

bool
Headers::empty() const noexcept {
  return _fields.empty();
}

Headers::const_iterator
Headers::begin() const noexcept {
  return _fields.begin();
}

Headers::const_iterator
Headers::end() const noexcept {
  return _fields.end();
}

bool
Headers::operator==(const Headers& other) const noexcept {
  return std::ranges::equal(_fields, other._fields, [](const Field& left, const Field& right) {
    return sameName(left.name, right.name) && left.value == right.value;
  });
}

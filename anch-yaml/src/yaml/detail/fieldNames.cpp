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
#include "yaml/detail/fieldNames.hpp"

#include <algorithm>
#include <ranges>
#include <tuple>

using anch::yaml::detail::FieldNames;

// Constructors +
FieldNames::FieldNames(): _names() {
  // Nothing to do
}
// Constructors -

// Methods +
bool
FieldNames::add(std::size_t first, std::string_view text, std::size_t offset) {
  if(_names.size() - first < MAX_SMALL) {
    for(std::size_t i = first ; i < _names.size() ; ++i) {
      if(_names[i].text == text) {
	return false;
      }
    }
  }
  _names.emplace_back(text, offset);
  return true;
}

std::optional<FieldNames::Name>
FieldNames::end(std::size_t first) {
  std::optional<Name> duplicate;
  if(_names.size() - first > MAX_SMALL) {
    const auto names = std::ranges::subrange(_names.begin() + static_cast<std::ptrdiff_t>(first), _names.end());
    std::ranges::sort(names, [](const Name& left, const Name& right) {
      return std::tie(left.text, left.offset) < std::tie(right.text, right.offset);
    });
    for(auto iter = std::next(names.begin()) ; iter != names.end() ; ++iter) {
      if(iter->text == std::prev(iter)->text && (!duplicate || iter->offset < duplicate->offset)) {
	duplicate = *iter;
      }
    }
  }
  _names.resize(first);
  return duplicate;
}
// Methods -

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
#include "yaml/detail/anchors.hpp"

#include <cstring>

using anch::yaml::EventType;
using anch::yaml::detail::Anchors;

// Constructors +
Anchors::Anchors(): _memory(), _nodes(), _collections(), _events(), _open(0), _replays() {
  // Nothing to do
}
// Constructors -

// Methods +
void
Anchors::clear() noexcept {
  _nodes.clear();
  _collections.clear();
  _events.clear();
  _memory.release();
}

std::string_view
Anchors::keep(std::string_view text) {
  if(text.empty()) {
    return "";
  }
  char* const copy = static_cast<char*>(_memory.allocate(text.size(), 1));
  std::memcpy(copy, text.data(), text.size());
  return std::string_view(copy, text.size());
}

void
Anchors::add(std::string_view name, EventType type, std::string_view text) {
  _nodes.insert_or_assign(name, Entry(type, text));
}

std::size_t
Anchors::begin(std::string_view name) {
  const std::size_t collection = _collections.size();
  _collections.push_back({.begin = _events.size(), .end = 0});
  _nodes.insert_or_assign(name, Entry(collection));
  ++_open;
  return collection;
}

void
Anchors::end(std::size_t collection) noexcept {
  _collections[collection].end = _events.size();
  --_open;
}

const Anchors::Entry*
Anchors::find(std::string_view name) const {
  const auto iter = _nodes.find(name);
  return iter == _nodes.end() ? nullptr : &iter->second;
}

void
Anchors::replay(std::size_t collection) {
  _replays.push_back(_collections[collection]);
}

const Anchors::Entry&
Anchors::next() {
  while(true) {
    Range& range = _replays.back();
    const Entry& entry = _events[range.begin++];
    if(range.begin == range.end) { // the last event is the end of the collection, never an alias
      _replays.pop_back();
    }
    if(!entry.isCollection()) {
      return entry;
    }
    replay(entry.collection());
  }
}
// Methods -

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
#include "oas/detail/validation/document.hpp"

#include <array>
#include <charconv>
#include <ranges>
#include <stdexcept>
#include <utility>
#include <vector>

using anch::json::Field;
using anch::json::Value;
using anch::oas::detail::validation::Document;


namespace {

  /*! Decode the percent encoded characters of a reference ( \c %7Bid%7D ) */
  std::string
  decode(std::string_view text) {
    std::string res;
    res.reserve(text.size());
    for(std::size_t i = 0 ; i < text.size() ; ++i) {
      unsigned char code = 0;
      const char* const digits = text.data() + i + 1;
      if(text[i] == '%' && i + 2 < text.size() && std::from_chars(digits, digits + 2, code, 16).ptr == digits + 2) {
	res += static_cast<char>(code);
	i += 2;
      } else {
	res += text[i];
      }
    }
    return res;
  }

}

// Constructors +
Document::Document(Value&& root, anch::oas::ValidatorOptions&& options):
  _root(std::move(root)), _options(std::move(options)), _mutex(), _patterns(), _patternsByText(), _patternsMemory(0),
  _anchorsSearch(), _anchors() {
  // Nothing to do
}
// Constructors -

// Methods +
const Value*
Document::resolve(std::string_view reference) {
  if(!reference.starts_with('#')) {
    return nullptr;
  }
  reference.remove_prefix(1);
  std::string decoded;
  if(reference.contains('%')) {
    decoded = decode(reference);
    reference = decoded;
  }
  if(reference.empty() || reference.starts_with('/')) {
    return _root.resolve(reference);
  }
  std::call_once(_anchorsSearch, [this]() { findAnchors(); });
  const auto found = _anchors.find(reference);
  return (found != _anchors.end()) ? found->second : nullptr;
}

std::optional<anch::val::Regex>
Document::pattern(const std::string& text, Work& work) {
  constexpr std::size_t OVERHEAD = 256; // nodes of the list and of the map
  constexpr std::size_t COMPILATION = 1000; // up to a few milliseconds: some short patterns are large programs
  {
    const std::lock_guard<std::mutex> lock(_mutex);
    const auto found = _patternsByText.find(text);
    if(found != _patternsByText.end()) {
      _patterns.splice(_patterns.begin(), _patterns, found->second);
      return found->second->regex;
    }
  }
  work.add(COMPILATION + text.size());
  std::optional<anch::val::Regex> regex;
  try {
    regex.emplace(text);
  } catch(const std::invalid_argument&) {
    // Pattern refused: it is kept too, so that it is not compiled again
  }
  const std::size_t memory = OVERHEAD + text.size() + (regex ? regex->memory() : 0);
  const std::lock_guard<std::mutex> lock(_mutex);
  if(memory <= _options.max_patterns_memory && !_patternsByText.contains(text)) { // compiled by another thread meanwhile
    while(_patternsMemory + memory > _options.max_patterns_memory) {
      _patternsMemory -= _patterns.back().memory;
      _patternsByText.erase(_patterns.back().text);
      _patterns.pop_back();
    }
    _patterns.push_front({.text = text, .regex = regex, .memory = memory});
    _patternsMemory += memory;
    _patternsByText.emplace(_patterns.front().text, _patterns.begin());
  }
  return regex;
}

void
Document::findAnchors() {
  static constexpr std::array<std::string_view, 5> CONTENTS = {"const", "default", "enum", "example", "examples"};
  std::vector<const Value*> values = {&_root}; // no recursion: a value which is not read from a text has no depth limit
  while(!values.empty()) {
    const Value* const value = values.back();
    values.pop_back();
    if(value->array() != nullptr) {
      for(const Value& item : *value->array() | std::views::reverse) {
	values.push_back(&item);
      }
    } else if(value->object() != nullptr) {
      for(const std::string_view name : {"$anchor", "$dynamicAnchor"}) {
	const Value* const anchor = value->find(name);
	if(anchor != nullptr && anchor->text() != nullptr) {
	  _anchors.emplace(*anchor->text(), value);
	}
      }
      for(const Field& field : value->object()->fields() | std::views::reverse) {
	if(std::ranges::find(CONTENTS, field.name) == CONTENTS.end()) {
	  values.push_back(&field.value);
	}
      }
    }
  }
}
// Methods -

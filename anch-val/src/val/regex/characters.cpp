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
#include "val/detail/regex/characters.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>

using anch::val::detail::regex::Character;
using anch::val::detail::regex::Range;
using anch::val::detail::regex::Ranges;

namespace {

  /*! Byte which is not in a valid sequence */
  constexpr Character INVALID{0xFFFD, 1};

  /*!
   * Continuation byte of an UTF-8 sequence
   */
  constexpr bool
  isContinuation(char c) noexcept {
    return (static_cast<unsigned char>(c) & 0xC0U) == 0x80U;
  }

}

// UTF-8 +
Character
anch::val::detail::regex::decodeSequence(std::string_view text, std::size_t position) noexcept {
  const uint32_t lead = static_cast<unsigned char>(text[position]);
  const std::size_t size = (lead >= 0xF0) ? 4 : (lead >= 0xE0) ? 3 : 2;
  if(lead < 0xC2 || lead > 0xF4 || size > text.size() - position) {
    return INVALID;
  }
  char32_t code = lead & (0x7FU >> size);
  for(std::size_t i = 1 ; i < size ; ++i) {
    const char next = text[position + i];
    if(!isContinuation(next)) {
      return INVALID;
    }
    code = (code << 6U) | (static_cast<unsigned char>(next) & 0x3FU);
  }
  // RFC 3629: no overlong encoding, no surrogate, no code point after U+10FFFF
  const char32_t first = (size == 4) ? 0x10000 : (size == 3) ? 0x800 : 0x80;
  if(code < first || (code >= 0xD800 && code <= 0xDFFF) || code > LAST_CHARACTER) {
    return INVALID;
  }
  return Character{code, size};
}

Character
anch::val::detail::regex::decodeSequenceBefore(std::string_view text, std::size_t position) noexcept {
  std::size_t start = position - 1;
  while(start > 0 && position - start < 4 && isContinuation(text[start])) {
    --start;
  }
  const Character res = anch::val::detail::regex::decode(text, start);
  return (start + res.size == position) ? res : INVALID;
}
// UTF-8 -

// Ranges +
Ranges
anch::val::detail::regex::merge(Ranges ranges) {
  std::ranges::sort(ranges);
  Ranges res;
  for(const Range& range : ranges) {
    if(!res.empty() && range.first <= res.back().last + 1) {
      res.back().last = std::max(res.back().last, range.last);
    } else {
      res.push_back(range);
    }
  }
  return res;
}

Ranges
anch::val::detail::regex::complement(Ranges ranges) {
  Ranges res;
  char32_t next = 0; // first character after the previous ranges
  for(const Range& range : anch::val::detail::regex::merge(std::move(ranges))) {
    if(range.first > next) {
      res.push_back({next, range.first - 1});
    }
    next = range.last + 1;
  }
  if(next <= LAST_CHARACTER) {
    res.push_back({next, LAST_CHARACTER});
  }
  return res;
}
// Ranges -

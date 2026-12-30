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
#include "yaml/detail/chars.hpp"

#include <algorithm>
#include <format>

using anch::yaml::detail::Position;

namespace {

  /*! Byte order mark */
  constexpr std::string_view BOM = "\xEF\xBB\xBF";

  /*!
   * Continuation byte of an UTF-8 sequence
   */
  constexpr bool
  isContinuation(char c) noexcept {
    return (static_cast<unsigned char>(c) & 0xC0) == 0x80;
  }

  /*!
   * Control character which is refused in a YAML text
   */
  constexpr bool
  isControl(char c) noexcept {
    return static_cast<unsigned char>(c) < 0x20 && c != '\t' && c != '\n' && c != '\r';
  }

  /*!
   * Size of the UTF-8 sequence of a non ASCII character (RFC 3629: no overlong encoding, no surrogate, code point up
   * to U+10FFFF), 0 when it is invalid
   */
  std::size_t
  sequence(std::string_view text) noexcept {
    const unsigned char lead = static_cast<unsigned char>(text[0]);
    std::size_t size = 0;
    unsigned char min = 0x80; // allowed values of the second byte
    unsigned char max = 0xBF;
    if(lead >= 0xC2 && lead <= 0xDF) {
      size = 2;
    } else if(lead >= 0xE0 && lead <= 0xEF) {
      size = 3;
      min = (lead == 0xE0) ? 0xA0 : min; // overlong encoding
      max = (lead == 0xED) ? 0x9F : max; // UTF-16 surrogates
    } else if(lead >= 0xF0 && lead <= 0xF4) {
      size = 4;
      min = (lead == 0xF0) ? 0x90 : min; // overlong encoding
      max = (lead == 0xF4) ? 0x8F : max; // > U+10FFFF
    }
    if(size == 0 || text.size() < size) {
      return 0;
    }
    const unsigned char second = static_cast<unsigned char>(text[1]);
    if(second < min || second > max || !std::ranges::all_of(text.substr(2, size - 2), isContinuation)) {
      return 0;
    }
    return size;
  }

  /*!
   * Block of ASCII characters without refused control character
   */
  bool
  isSimple(std::string_view block) noexcept {
    unsigned found = 0;
    for(char c : block) { // no branch: the loop is vectorized
      found |= (static_cast<unsigned char>(c) & 0x80U) | (isControl(c) ? 1U : 0U);
    }
    return found == 0;
  }

}

std::size_t
anch::yaml::detail::characters(std::string_view text) noexcept {
  std::size_t count = 0;
  for(char c : text) {
    count += isContinuation(c) ? 0U : 1U;
  }
  return count;
}

void
anch::yaml::detail::append(std::string& out, uint32_t c) {
  if(c < 0x80) {
    out += static_cast<char>(c);
  } else if(c < 0x800) {
    out += static_cast<char>(0xC0 | (c >> 6));
    out += static_cast<char>(0x80 | (c & 0x3F));
  } else if(c < 0x10000) {
    out += static_cast<char>(0xE0 | (c >> 12));
    out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (c & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (c >> 18));
    out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (c & 0x3F));
  }
}

std::size_t
anch::yaml::detail::findInvalid(std::string_view text) noexcept {
  constexpr std::size_t BLOCK = 64;
  std::size_t index = 0;
  while(index < text.size()) {
    const std::size_t stop = std::min(index + BLOCK, text.size());
    if(isSimple(text.substr(index, stop - index))) {
      index = stop;
      continue;
    }
    while(index < stop) { // the last sequence can end after the block
      std::size_t size = 1;
      if((static_cast<unsigned char>(text[index]) & 0x80) != 0) {
	size = sequence(text.substr(index));
      } else if(isControl(text[index])) {
	size = 0;
      }
      if(size == 0) {
	return index;
      }
      index += size;
    }
  }
  return std::string_view::npos;
}

std::string
anch::yaml::detail::quote(std::string_view text) {
  constexpr std::size_t MAX = 64;
  const bool truncated = text.size() > MAX;
  if(truncated) {
    std::size_t size = MAX;
    while(size > 0 && isContinuation(text[size])) { // a character is not cut
      --size;
    }
    text = text.substr(0, size);
  }
  std::string res(1, '\'');
  for(std::size_t i = 0 ; i < text.size() ; ++i) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    if(c < 0x20 || c == 0x7F) {
      res += std::format("\\x{:02x}", c);
    } else if(c == 0xC2 && i + 1 < text.size() && static_cast<unsigned char>(text[i + 1]) < 0xA0) { // U+0080 - U+009F
      res += std::format("\\x{:02x}", static_cast<unsigned char>(text[++i]));
    } else {
      res += text[i];
    }
  }
  res += truncated ? "...'" : "'";
  return res;
}

void
Position::move(std::string_view text, std::size_t target) noexcept {
  if(target < offset) {
    *this = Position();
  }
  if(offset == 0 && target >= BOM.size() && text.starts_with(BOM)) {
    offset = BOM.size(); // it is not a character of the first line
  }
  const char* const end = text.data() + text.size();
  const char* const stop = text.data() + target;
  const char* iter = text.data() + offset;
  while((iter = find<'\n', '\r'>(iter, stop)) != stop) {
    const char* const next = afterBreak(iter, end);
    if(next > stop) { // between CR and LF
      break;
    }
    ++line;
    column = 1;
    offset = static_cast<std::size_t>(next - text.data());
    iter = next;
  }
  column += characters(text.substr(offset, target - offset));
  offset = target;
}

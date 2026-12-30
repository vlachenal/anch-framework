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
#include "json/detail/pointer.hpp"

#include <charconv>
#include <system_error>

void
anch::json::detail::appendField(std::string& pointer, std::string_view name) {
  pointer.reserve(pointer.size() + name.size() + 1);
  pointer += '/';
  for(const char c : name) {
    switch(c) {
    case '~':
      pointer += "~0";
      break;
    case '/':
      pointer += "~1";
      break;
    default:
      pointer += c;
    }
  }
}

void
anch::json::detail::appendIndex(std::string& pointer, std::size_t index) {
  pointer += '/';
  pointer += std::to_string(index);
}

std::optional<std::string>
anch::json::detail::readField(std::string_view token) {
  std::string name;
  name.reserve(token.size());
  for(std::size_t i = 0 ; i < token.size() ; ++i) {
    if(token[i] != '~') {
      name += token[i];
      continue;
    }
    ++i;
    if(i == token.size() || (token[i] != '0' && token[i] != '1')) {
      return std::nullopt;
    }
    name += (token[i] == '0') ? '~' : '/';
  }
  return name;
}

std::optional<std::size_t>
anch::json::detail::readIndex(std::string_view token) noexcept {
  if(token.size() > 1 && token.front() == '0') { // leading zeros are not allowed
    return std::nullopt;
  }
  const char* const end = token.data() + token.size();
  std::size_t index = 0;
  const std::from_chars_result res = std::from_chars(token.data(), end, index); // no sign: unsigned number
  return (res.ec == std::errc() && res.ptr == end) ? std::optional<std::size_t>(index) : std::nullopt;
}

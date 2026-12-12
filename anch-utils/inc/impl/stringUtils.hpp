/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2020 Vincent Lachenal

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

inline void
anch::toLower(std::string& value) {
  std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c){ return std::tolower(c); });
}

inline void
anch::toUpper(std::string& value) {
  std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c){ return std::toupper(c); });
}

namespace anch::detail {

  /*!
   * Hexadecimal digit value
   *
   * \param c the character
   *
   * \return the value, \c -1 when \c c is not an hexadecimal digit
   */
  inline int
  hexValue(char c) noexcept {
    if(c >= '0' && c <= '9') {
      return c - '0';
    }
    if(c >= 'a' && c <= 'f') {
      return c - 'a' + 10;
    }
    if(c >= 'A' && c <= 'F') {
      return c - 'A' + 10;
    }
    return -1;
  }

}  // anch::detail

inline std::optional<std::string>
anch::percentDecode(std::string_view value, bool plusAsSpace) {
  std::string res;
  res.reserve(value.size());
  for(std::size_t i = 0 ; i < value.size() ; ++i) {
    const char c = value[i];
    if(c == '%') {
      if(i + 2 >= value.size()) {
	return std::nullopt;
      }
      const int high = anch::detail::hexValue(value[i + 1]);
      const int low = anch::detail::hexValue(value[i + 2]);
      if(high < 0 || low < 0) {
	return std::nullopt;
      }
      res += static_cast<char>(high * 16 + low);
      i += 2;
    } else if(plusAsSpace && c == '+') {
      res += ' ';
    } else {
      res += c;
    }
  }
  return res;
}

inline std::string
anch::percentEncode(std::string_view value) {
  static constexpr std::string_view HEX = "0123456789ABCDEF";
  std::string res;
  res.reserve(value.size());
  for(const char c : value) {
    const bool unreserved = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
      || c == '-' || c == '.' || c == '_' || c == '~';
    if(unreserved) {
      res += c;
    } else {
      const auto byte = static_cast<unsigned char>(c);
      res += '%';
      res += HEX[byte >> 4];
      res += HEX[byte & 0x0F];
    }
  }
  return res;
}

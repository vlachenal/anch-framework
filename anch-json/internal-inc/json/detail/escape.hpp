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
#pragma once

#include <array>
#include <string_view>

/*!
 * Escape sequences of JSON strings (RFC 8259)
 */
namespace anch::json::detail {

  /*!
   * Get the escape sequence of a character
   *
   * \param c the character: \c '"' , \c '\\' or a control character
   * \param buffer the buffer used by the \c \\u00XX sequences
   *
   * \return the escape sequence (valid as long as the buffer)
   */
  inline std::string_view
  escapeSequence(char c, std::array<char, 6>& buffer) noexcept {
    switch(c) {
    case '"':
      return "\\\"";
    case '\\':
      return "\\\\";
    case '\b':
      return "\\b";
    case '\f':
      return "\\f";
    case '\n':
      return "\\n";
    case '\r':
      return "\\r";
    case '\t':
      return "\\t";
    default: // other control characters
      {
	constexpr std::string_view HEX = "0123456789abcdef";
	const unsigned char uc = static_cast<unsigned char>(c);
	buffer = {'\\', 'u', '0', '0', HEX[uc >> 4], HEX[uc & 0x0F]};
	return std::string_view(buffer.data(), buffer.size());
      }
    }
  }

}  // anch::json::detail

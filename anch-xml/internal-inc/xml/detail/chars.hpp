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

// XML 1.0 (fifth edition) characters and names, and UTF-8 encoding (internal to anch-xml)

#include <cstddef>
#include <string>
#include <string_view>

namespace anch::xml::detail {

  /*! End of input */
  constexpr char32_t END = 0xFFFFFFFF;

  /*! Invalid UTF-8 sequence */
  constexpr char32_t INVALID = 0xFFFFFFFE;

  /*!
   * XML character (Char production)
   *
   * \param c the code point
   *
   * \return \c true when the character can be in a document
   */
  constexpr bool
  isChar(char32_t c) {
    return c == 0x9 || c == 0xA || c == 0xD || (c >= 0x20 && c <= 0xD7FF) || (c >= 0xE000 && c <= 0xFFFD)
      || (c >= 0x10000 && c <= 0x10FFFF);
  }

  /*!
   * XML white space (S production)
   *
   * \param c the code point
   *
   * \return \c true for space, tabulation, line feed and carriage return
   */
  constexpr bool
  isSpace(char32_t c) {
    return c == 0x20 || c == 0x9 || c == 0xA || c == 0xD;
  }

  /*!
   * Name start character, colon excluded (NameStartChar production of XML, NCName of namespaces)
   *
   * \param c the code point
   *
   * \return \c true when a name can start with the character
   */
  constexpr bool
  isNameStart(char32_t c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || (c >= 0xC0 && c <= 0xD6)
      || (c >= 0xD8 && c <= 0xF6) || (c >= 0xF8 && c <= 0x2FF) || (c >= 0x370 && c <= 0x37D)
      || (c >= 0x37F && c <= 0x1FFF) || (c >= 0x200C && c <= 0x200D) || (c >= 0x2070 && c <= 0x218F)
      || (c >= 0x2C00 && c <= 0x2FEF) || (c >= 0x3001 && c <= 0xD7FF) || (c >= 0xF900 && c <= 0xFDCF)
      || (c >= 0xFDF0 && c <= 0xFFFD) || (c >= 0x10000 && c <= 0xEFFFF);
  }

  /*!
   * Name character, colon excluded (NameChar production of XML, NCName of namespaces)
   *
   * \param c the code point
   *
   * \return \c true when a name can contain the character
   */
  constexpr bool
  isNameChar(char32_t c) {
    return isNameStart(c) || c == '-' || c == '.' || (c >= '0' && c <= '9') || c == 0xB7
      || (c >= 0x300 && c <= 0x36F) || (c >= 0x203F && c <= 0x2040);
  }

  /*!
   * Append a code point encoded in UTF-8
   *
   * \param out the string
   * \param c the code point
   */
  inline void
  append(std::string& out, char32_t c) {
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

  /*!
   * Decode the next code point of a UTF-8 text
   *
   * \param text the text
   * \param index the index of the code point, moved after it
   *
   * \return the code point, \ref INVALID for an invalid sequence (overlong, surrogate, truncated, ...)
   */
  inline char32_t
  decode(std::string_view text, std::size_t& index) {
    const auto byte = [&text](std::size_t i) -> char32_t {
      return static_cast<unsigned char>(text[i]);
    };
    const char32_t lead = byte(index++);
    if(lead < 0x80) {
      return lead;
    }
    std::size_t count = 0;
    char32_t c = 0;
    char32_t min = 0;
    char32_t max = 0xBF;
    if(lead >= 0xC2 && lead <= 0xDF) {
      count = 1;
      c = lead & 0x1F;
    } else if(lead >= 0xE0 && lead <= 0xEF) {
      count = 2;
      c = lead & 0x0F;
      min = (lead == 0xE0) ? 0xA0 : 0x80;
      max = (lead == 0xED) ? 0x9F : 0xBF;
    } else if(lead >= 0xF0 && lead <= 0xF4) {
      count = 3;
      c = lead & 0x07;
      min = (lead == 0xF0) ? 0x90 : 0x80;
      max = (lead == 0xF4) ? 0x8F : 0xBF;
    } else {
      return INVALID;
    }
    for(std::size_t i = 0 ; i < count ; ++i) {
      if(index >= text.size()) {
	return INVALID;
      }
      const char32_t next = byte(index);
      if(next < ((i == 0 && min != 0) ? min : 0x80) || next > ((i == 0) ? max : 0xBF)) {
	return INVALID;
      }
      c = (c << 6) | (next & 0x3F);
      ++index;
    }
    return c;
  }

  /*!
   * Check a qualified name: \c local or \c prefix:local , each part being an NCName
   *
   * \param name the name
   *
   * \return \c true when the name is valid
   */
  inline bool
  isQName(std::string_view name) {
    bool start = true;
    bool colon = false;
    std::size_t index = 0;
    while(index < name.size()) {
      const char32_t c = decode(name, index);
      if(c == ':') {
	if(colon || start) {
	  return false;
	}
	colon = true;
	start = true;
	continue;
      }
      if(start ? !isNameStart(c) : !isNameChar(c)) {
	return false;
      }
      start = false;
    }
    return !start;
  }

}  // anch::xml::detail

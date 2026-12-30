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
#pragma once

// Characters of a YAML text: classes, search, UTF-8 (internal to anch-yaml)

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

namespace anch::yaml::detail {

  // Classes of characters +
  /*! White spaces: space, tabulation */
  constexpr uint8_t BLANK = 0x01;

  /*! Line breaks: line feed, carriage return */
  constexpr uint8_t BREAK = 0x02;

  /*! Indicators of the flow collections: <tt>, [ ] { }</tt> */
  constexpr uint8_t FLOW = 0x04;

  /*! Characters which can end a plain scalar, according to their neighbours: <tt>: \#</tt> */
  constexpr uint8_t PLAIN_STOP = 0x08;

  /*! Indicators which can not be the first character of a plain scalar */
  constexpr uint8_t INDICATOR = 0x10;

  /*! Characters of the handles of the tags: ASCII letters, digits, \c - */
  constexpr uint8_t WORD = 0x20;

  /*! Characters of the tags (URI characters) */
  constexpr uint8_t URI = 0x40;

  /*! Classes of each character */
  constexpr std::array<uint8_t, 256> CLASSES = []() {
    std::array<uint8_t, 256> classes{};
    const auto add = [&classes](std::string_view chars, unsigned value) {
      for(char c : chars) {
	classes[static_cast<unsigned char>(c)] = static_cast<uint8_t>(classes[static_cast<unsigned char>(c)] | value);
      }
    };
    add(" \t", BLANK);
    add("\n\r", BREAK);
    add(",[]{}", FLOW);
    add(":#", PLAIN_STOP);
    add(",[]{}#&*!|>'\"%@`", INDICATOR);
    add("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz-", WORD | URI);
    add("%#;/?:@&=+$,_.!~*'()[]", URI);
    return classes;
  }();

  /*!
   * Check if a character is in some classes
   *
   * \param c the character
   * \param classes the classes
   *
   * \return \c true when it is in one of them
   */
  constexpr bool
  is(char c, unsigned classes) noexcept {
    return (CLASSES[static_cast<unsigned char>(c)] & classes) != 0;
  }

  /*!
   * Check if a character is a decimal digit
   *
   * \param c the character
   *
   * \return \c true for a digit
   */
  constexpr bool
  isDigit(char c) noexcept {
    return c >= '0' && c <= '9';
  }

  /*!
   * Value of a hexadecimal digit
   *
   * \param c the character
   *
   * \return the value, \c -1 when the character is not a digit
   */
  constexpr int
  hexValue(char c) noexcept {
    if(isDigit(c)) {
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
  // Classes of characters -

  // Search +
  /*!
   * Find the first character equal to one of \c C : 8 characters are checked at once on little-endian processors
   *
   * \tparam C the characters
   *
   * \param iter the first character of the text
   * \param end the end of the text
   *
   * \return the character, \c end when there is none
   */
  template<char... C>
  inline const char*
  find(const char* iter, const char* end) noexcept {
    if constexpr (std::endian::native == std::endian::little) {
      constexpr uint64_t ONES = 0x0101010101010101ULL;
      constexpr uint64_t HIGHS = 0x8080808080808080ULL;
      // High bit set for the null bytes. Subtraction borrows come only from them: they can flag following bytes, never
      // a previous one.
      const auto nulls = [](uint64_t word) {
	return (word - ONES) & ~word & HIGHS;
      };
      while(end - iter >= 8) {
	uint64_t word;
	std::memcpy(&word, iter, sizeof(word));
	const uint64_t found = (nulls(word ^ (ONES * static_cast<unsigned char>(C))) | ...);
	if(found != 0) {
	  return iter + (std::countr_zero(found) / 8);
	}
	iter += 8;
      }
    }
    while(iter != end && ((*iter != C) && ...)) {
      ++iter;
    }
    return iter;
  }

  /*!
   * Skip white spaces
   *
   * \param iter the first character
   * \param end the end of the text
   *
   * \return the first character which is not a white space
   */
  inline const char*
  afterBlanks(const char* iter, const char* end) noexcept {
    while(iter != end && is(*iter, BLANK)) {
      ++iter;
    }
    return iter;
  }

  /*!
   * Skip spaces (indentation: tabulations are not accepted)
   *
   * \param iter the first character
   * \param end the end of the text
   *
   * \return the first character which is not a space
   */
  inline const char*
  afterSpaces(const char* iter, const char* end) noexcept {
    while(iter != end && *iter == ' ') {
      ++iter;
    }
    return iter;
  }

  /*!
   * Remove the white spaces at the end of a text
   *
   * \param begin the beginning of the text
   * \param end the end of the text
   *
   * \return the end of the text without its last white spaces
   */
  inline const char*
  beforeBlanks(const char* begin, const char* end) noexcept {
    while(end != begin && is(end[-1], BLANK)) {
      --end;
    }
    return end;
  }

  /*!
   * Skip a line break ( \c CRLF is one line break)
   *
   * \param iter the line feed or the carriage return
   * \param end the end of the text
   *
   * \return the beginning of the next line
   */
  inline const char*
  afterBreak(const char* iter, const char* end) noexcept {
    return (*iter == '\r' && end - iter > 1 && iter[1] == '\n') ? iter + 2 : iter + 1;
  }
  // Search -

  // UTF-8 +
  /*!
   * Number of characters of a text
   *
   * \param text the text
   *
   * \return the number of characters (code points)
   */
  std::size_t characters(std::string_view text) noexcept;

  /*!
   * Append a character to a text
   *
   * \param out the text
   * \param c the code point (valid)
   */
  void append(std::string& out, uint32_t c);

  /*!
   * Find the first byte which can not be in a YAML text: invalid UTF-8 sequence, control character lower than \c 0x20
   * (tabulation and line breaks are accepted)
   *
   * \param text the text
   *
   * \return its index, \c std::string_view::npos when the text is valid
   */
  std::size_t findInvalid(std::string_view text) noexcept;

  /*!
   * Text of the document in an error message: between quotes, truncated when it is long, control characters escaped
   *
   * \param text the text
   *
   * \return the quoted text
   */
  std::string quote(std::string_view text);
  // UTF-8 -

  /*!
   * \brief Position in a text
   */
  struct Position {
    /*! Number of bytes before the position */
    std::size_t offset = 0;
    /*! Line (from 1) */
    std::size_t line = 1;
    /*! Column (characters, from 1) */
    std::size_t column = 1;

    /*!
     * Move to another position. Moving forward reads only the text between the two positions.
     *
     * \param text the whole text
     * \param target the number of bytes before the new position
     */
    void move(std::string_view text, std::size_t target) noexcept;
  };

}  // anch::yaml::detail

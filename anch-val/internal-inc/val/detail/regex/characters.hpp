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

// Characters of the patterns and of the texts: UTF-8 decoding, ranges of characters (internal to anch-val)

#include <compare>
#include <cstddef>
#include <string_view>
#include <vector>

namespace anch::val::detail::regex {

  /*! Last Unicode character */
  constexpr char32_t LAST_CHARACTER = 0x10FFFF;

  // UTF-8 +
  /*!
   * \brief Character of an UTF-8 text
   */
  struct Character {
    /*! Code point, U+FFFD for a byte which is not in a valid sequence */
    char32_t code;

    /*! Number of bytes, \c 1 for a byte which is not in a valid sequence */
    std::size_t size;

    /*!
     * Check if the character is a valid sequence
     *
     * \return \c false for a byte which is not in a valid sequence
     */
    constexpr bool
    valid() const noexcept {
      return size > 1 || code < 0x80;
    }
  };

  /*!
   * Decode the character which starts with a non ASCII byte
   *
   * \param text the text
   * \param position the position of the byte
   *
   * \return the character
   */
  Character decodeSequence(std::string_view text, std::size_t position) noexcept;

  /*!
   * Decode the character which ends with a non ASCII byte
   *
   * \param text the text
   * \param position the position after the byte
   *
   * \return the character
   */
  Character decodeSequenceBefore(std::string_view text, std::size_t position) noexcept;

  /*!
   * Decode the character which starts at a position
   *
   * \param text the text
   * \param position the position, before the end of the text
   *
   * \return the character
   */
  inline Character
  decode(std::string_view text, std::size_t position) noexcept {
    const unsigned char byte = static_cast<unsigned char>(text[position]);
    return (byte < 0x80) ? Character{byte, 1} : anch::val::detail::regex::decodeSequence(text, position);
  }

  /*!
   * Decode the character which ends at a position: the characters are the same ones in both directions
   *
   * \param text the text
   * \param position the position, after the start of the text
   *
   * \return the character
   */
  inline Character
  decodeBefore(std::string_view text, std::size_t position) noexcept {
    const unsigned char byte = static_cast<unsigned char>(text[position - 1]);
    return (byte < 0x80) ? Character{byte, 1} : anch::val::detail::regex::decodeSequenceBefore(text, position);
  }
  // UTF-8 -

  // Ranges +
  /*!
   * \brief Range of characters
   */
  struct Range {
    /*! First character */
    char32_t first;

    /*! Last character */
    char32_t last;

    /*!
     * Order of the ranges: first characters, then last ones
     */
    auto operator<=>(const Range&) const = default;
  };

  /*! Ranges of characters */
  using Ranges = std::vector<anch::val::detail::regex::Range>;

  /*!
   * Sort ranges, and merge the ones which have common characters or which follow each other
   *
   * \param ranges the ranges
   *
   * \return the same characters in sorted and separate ranges
   */
  Ranges merge(Ranges ranges);

  /*!
   * Get the other characters
   *
   * \param ranges the ranges
   *
   * \return the characters which are not in these ranges, in sorted and separate ranges
   */
  Ranges complement(Ranges ranges);
  // Ranges -

}  // anch::val::detail::regex

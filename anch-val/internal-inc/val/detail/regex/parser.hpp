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

// Syntax tree of a pattern (internal to anch-val)

#include "val/detail/regex/characters.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>
#include <vector>

namespace anch::val::detail::regex {

  /*! Maximum number of characters of a pattern */
  constexpr std::size_t MAX_CHARACTERS = 65'536;

  /*! Maximum number of nested groups: the functions which read and compile a pattern are recursive */
  constexpr std::size_t MAX_NESTED_GROUPS = 100;

  /*! Maximum of a quantifier without upper bound: \c * , \c + , \c {n,} */
  constexpr uint32_t UNBOUNDED = std::numeric_limits<uint32_t>::max();

  /*!
   * \brief Node of the syntax tree of a pattern
   *
   * The tree has neither element without effect ( \c () , \c a{0} , except as the content of a choice or of a lookaround)
   * nor sequence or repetition of a single element ( \c (?:a){1} ): the elements which are repeated are compiled as many
   * times, and the time needed to compile a pattern depends only on its number of instructions, which is limited.
   */
  struct Node {
    /*! Type of a node */
    enum class Type : uint8_t {
      /*! The character \c character */
      CHARACTER,
      /*! One character of the set \c set */
      SET,
      /*! The children, one after the other */
      SEQUENCE,
      /*! One of the children */
      CHOICE,
      /*! The child, from \c min to \c max times */
      REPEAT,
      /*! Condition: the child is found after the position, or before it when \c behind is \c true */
      LOOKAROUND,
      /*! Condition: start of the text */
      TEXT_START,
      /*! Condition: end of the text */
      TEXT_END,
      /*! Condition: start or end of a word */
      WORD_BOUNDARY,
      /*! Condition: neither the start nor the end of a word */
      NOT_WORD_BOUNDARY
    };

    /*! Type */
    Type type;

    /*! Character */
    char32_t character = 0;

    /*! Index of the set of characters */
    uint32_t set = 0;

    /*! Minimum number of times */
    uint32_t min = 0;

    /*! Maximum number of times, \c UNBOUNDED when there is none */
    uint32_t max = 0;

    /*! The child is before the position */
    bool behind = false;

    /*! The child is not found */
    bool negative = false;

    /*! Children */
    std::vector<Node> children = {};
  };

  /*!
   * \brief Syntax tree of a pattern
   */
  struct Tree {
    /*! Root */
    anch::val::detail::regex::Node root;

    /*! Sets of characters: sorted and separate ranges. They are not in the nodes, which can be repeated. */
    std::vector<anch::val::detail::regex::Ranges> sets;
  };

  /*!
   * Refuse a pattern. The message gives its first characters: 200 bytes at most, with escaped control characters.
   *
   * \param pattern the pattern
   * \param reason the reason
   *
   * \throw std::invalid_argument always
   */
  [[noreturn]] void refuse(std::string_view pattern, std::string_view reason);

  /*!
   * Read a pattern
   *
   * \param pattern the pattern
   *
   * \return its syntax tree
   *
   * \throw std::invalid_argument the pattern is invalid or not supported
   */
  Tree parse(std::string_view pattern);

}  // anch::val::detail::regex

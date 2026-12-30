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

// Program of a pattern (internal to anch-val)

#include "val/detail/regex/characters.hpp"
#include "val/detail/regex/parser.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace anch::val::detail::regex {

  /*! Maximum number of instructions: a repeated node is compiled several times ( \c a{100} : 100 instructions) */
  constexpr std::size_t MAX_INSTRUCTIONS = 50'000;

  /*! Maximum number of lookarounds: a search needs one bit by byte of the text for each one */
  constexpr std::size_t MAX_LOOKAROUNDS = 32;

  /*!
   * \brief Operation of an instruction
   */
  enum class Operation : uint8_t {
    /*! Read the character \c first */
    CHARACTER,
    /*! Read a character of the set \c first */
    SET,
    /*! Continue with the instructions \c first and \c second */
    FORK,
    /*! Continue with the instruction \c first */
    JUMP,
    /*! Continue at the start of the text */
    TEXT_START,
    /*! Continue at the end of the text */
    TEXT_END,
    /*! Continue at the start and at the end of a word */
    WORD_BOUNDARY,
    /*! Continue everywhere but at the start and at the end of a word */
    NOT_WORD_BOUNDARY,
    /*! Continue at the positions where the lookaround \c first is true */
    LOOKAROUND,
    /*! End of a part of the program */
    MATCH
  };

  /*!
   * \brief Instruction: the next one follows it, unless its operation gives another one
   */
  struct Instruction {
    /*! Operation */
    anch::val::detail::regex::Operation operation;

    /*! First parameter */
    uint32_t first;

    /*! Second parameter */
    uint32_t second;
  };

  /*!
   * \brief Set of characters
   */
  struct Set {
    /*! ASCII characters: one bit by character */
    std::array<uint64_t, 2> ascii;

    /*! Other characters: index of their first range */
    uint32_t begin;

    /*! Other characters: index after their last range */
    uint32_t end;
  };

  /*!
   * \brief Part of a program: the pattern, or the content of a lookaround
   *
   * The content of a lookahead is compiled from its end to its start: it is searched in this direction, from the end of
   * the text.
   */
  struct Part {
    /*! First instruction */
    uint32_t start = 0;

    /*! Direction of the search: from the start of the text to its end, or from its end to its start */
    bool forward = true;

    /*! The part is only searched from the first position: it starts with \c ^ (with \c $ in the other direction) */
    bool anchored = false;

    /*! The lookaround is true where its content is not found */
    bool negative = false;
  };

  /*!
   * \brief Program of a pattern
   */
  struct Program {
    /*! Instructions of the pattern, then the ones of the lookarounds */
    std::vector<anch::val::detail::regex::Instruction> instructions = {};

    /*! Sets of characters */
    std::vector<anch::val::detail::regex::Set> sets = {};

    /*! Ranges of all the sets */
    anch::val::detail::regex::Ranges ranges = {};

    /*! Pattern */
    anch::val::detail::regex::Part pattern = {};

    /*! Lookarounds: a lookaround is before the ones that it contains */
    std::vector<anch::val::detail::regex::Part> lookarounds = {};
  };

  /*!
   * Compile a pattern
   *
   * \param pattern the pattern
   *
   * \return its program
   *
   * \throw std::invalid_argument the pattern is invalid or not supported
   */
  Program compile(std::string_view pattern);

}  // anch::val::detail::regex

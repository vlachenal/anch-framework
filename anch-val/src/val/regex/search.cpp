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
#include "val/detail/regex/search.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>
#include <utility>
#include <vector>

using anch::val::detail::regex::Character;
using anch::val::detail::regex::Instruction;
using anch::val::detail::regex::Operation;
using anch::val::detail::regex::Part;
using anch::val::detail::regex::Program;
using anch::val::detail::regex::Range;
using anch::val::detail::regex::Set;

namespace {

  /*! Number of visited instructions between two readings of the clock */
  constexpr std::size_t CLOCK_PERIOD = 16'384;

  /*!
   * Character of a word ( \c \\w ), given by the byte of its UTF-8 sequence which is beside the position
   */
  constexpr bool
  isWord(char c) noexcept {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
  }

  /*!
   * \brief Search of a program in a text
   *
   * A state is an instruction which waits for a character. The states of a position are the ones of all the paths which
   * reach it: a state is kept once, so their number is limited by the size of the program.\n
   * The lookarounds are conditions which only depend on the position. Each one is evaluated for all the positions with
   * one more reading of the text, instead of one search by position.
   */
  class Search {
  private:
    // Attributes +
    /*! Program */
    const Program& _program;

    /*! Text */
    std::string_view _text;

    /*! Time when the search is stopped */
    std::chrono::steady_clock::time_point _deadline;

    /*! States of the current position */
    std::pmr::vector<uint32_t> _states;

    /*! Instructions to visit at the current position */
    std::pmr::vector<uint32_t> _waiting;

    /*! Last step which has visited each instruction */
    std::pmr::vector<uint64_t> _visits;

    /*! Current step: each part of the program has one step by position */
    uint64_t _step;

    /*! Number of 64 bits words of the results of a lookaround */
    std::size_t _words;

    /*! Results of the lookarounds: one bit by position */
    std::pmr::vector<uint64_t> _lookarounds;
    // Attributes -

  public:
    // Constructors +
    /*!
     * Search of a program in a text
     *
     * \param program the program
     * \param text the text
     * \param deadline the time when the search is stopped
     * \param memory the memory of the search
     */
    Search(const Program& program, std::string_view text, std::chrono::steady_clock::time_point deadline,
	   std::pmr::memory_resource* memory):
      _program(program),
      _text(text),
      _deadline(deadline),
      _states(program.instructions.size(), 0, memory),
      _waiting(program.instructions.size(), 0, memory),
      _visits(program.instructions.size(), 0, memory),
      _step(0),
      _words(text.size() / 64 + 1),
      _lookarounds(_words * program.lookarounds.size(), 0, memory) {
      // Nothing to do
    }
    // Constructors -

    // Methods +
    /*!
     * Search the pattern
     *
     * \return \c true when the pattern is found, no value when the search has been stopped
     */
    std::optional<bool>
    run() {
      for(std::size_t i = _program.lookarounds.size() ; i > 0 ; --i) { // the ones which are in other ones first
	const std::span<uint64_t> results = std::span(_lookarounds).subspan((i - 1) * _words, _words);
	const auto save = [results](std::size_t position) {
	  results[position / 64] |= uint64_t{1} << (position % 64);
	  return false;
	};
	const Part& part = _program.lookarounds[i - 1];
	if(!(part.forward ? follow<true>(part, save) : follow<false>(part, save))) {
	  return std::nullopt;
	}
      }
      return follow<true>(_program.pattern, [](std::size_t) { return true; });
    }

  private:
    /*!
     * Follow the paths of a part of the program
     *
     * \tparam FORWARD the direction
     *
     * \param part the part
     * \param found the function called with each position where the part is found: \c true to stop
     *
     * \return \c true when \c found has returned \c true , no value when the search has been stopped
     */
    template<bool FORWARD, typename F>
    std::optional<bool>
    follow(const Part& part, F&& found) {
      const std::span<const Instruction> instructions = _program.instructions;
      const std::size_t end = FORWARD ? _text.size() : 0;
      std::size_t position = FORWARD ? 0 : _text.size();
      std::size_t visited = 0; // instructions since the last reading of the clock
      std::size_t waiting = 0;
      _waiting[waiting++] = part.start;
      while(true) {
	// Instructions reached without reading a character
	const uint64_t step = ++_step;
	std::size_t states = 0;
	bool matches = false;
	while(waiting > 0) {
	  uint32_t index = _waiting[--waiting];
	  while(std::exchange(_visits[index], step) != step) {
	    ++visited;
	    const Instruction& instruction = instructions[index];
	    if(instruction.operation == Operation::CHARACTER || instruction.operation == Operation::SET) {
	      _states[states++] = index;
	      break;
	    }
	    if(instruction.operation == Operation::MATCH) {
	      matches = true;
	      break;
	    }
	    if(instruction.operation == Operation::FORK) {
	      _waiting[waiting++] = instruction.second;
	      index = instruction.first;
	    } else if(instruction.operation == Operation::JUMP) {
	      index = instruction.first;
	    } else if(isTrue(instruction, position)) {
	      ++index;
	    } else {
	      break;
	    }
	  }
	}
	if(matches && found(position)) {
	  return true;
	}
	if(position == end || (states == 0 && part.anchored)) {
	  return false;
	}
	if(visited >= CLOCK_PERIOD) {
	  visited = 0;
	  if(std::chrono::steady_clock::now() >= _deadline) {
	    return std::nullopt;
	  }
	}
	// Next character
	const Character character = FORWARD ? anch::val::detail::regex::decode(_text, position)
	  : anch::val::detail::regex::decodeBefore(_text, position);
	position = FORWARD ? position + character.size : position - character.size;
	for(std::size_t i = 0 ; i < states ; ++i) {
	  if(reads(instructions[_states[i]], character.code)) {
	    _waiting[waiting++] = _states[i] + 1;
	  }
	}
	if(!part.anchored) {
	  _waiting[waiting++] = part.start;
	}
      }
    }

    /*! Check if an instruction reads a character */
    bool
    reads(const Instruction& instruction, char32_t c) const noexcept {
      if(instruction.operation == Operation::CHARACTER) {
	return instruction.first == c;
      }
      const Set& set = _program.sets[instruction.first];
      if(c <= 0x7F) {
	return ((set.ascii[c / 64] >> (c % 64)) & 1U) != 0;
      }
      const auto first = _program.ranges.begin() + set.begin;
      const auto next = std::ranges::upper_bound(first, _program.ranges.begin() + set.end, c, {}, &Range::first);
      return next != first && c <= std::prev(next)->last;
    }

    /*! Check the condition of an instruction at a position */
    bool
    isTrue(const Instruction& instruction, std::size_t position) const noexcept {
      switch(instruction.operation) {
      case Operation::TEXT_START:
	return position == 0;
      case Operation::TEXT_END:
	return position == _text.size();
      case Operation::WORD_BOUNDARY:
      case Operation::NOT_WORD_BOUNDARY: {
	const bool before = position > 0 && isWord(_text[position - 1]);
	const bool after = position < _text.size() && isWord(_text[position]);
	return (before != after) == (instruction.operation == Operation::WORD_BOUNDARY);
      }
      case Operation::LOOKAROUND: {
	const uint64_t word = _lookarounds[instruction.first * _words + position / 64];
	return (((word >> (position % 64)) & 1U) != 0) != _program.lookarounds[instruction.first].negative;
      }
      default:
	return false;
      }
    }
    // Methods -

  };

}

std::optional<bool>
anch::val::detail::regex::search(const Program& program, std::string_view text,
				 std::chrono::steady_clock::time_point deadline) {
  std::array<std::byte, 4096> buffer; // enough for the usual patterns
  std::pmr::monotonic_buffer_resource memory(buffer.data(), buffer.size());
  return Search(program, text, deadline, &memory).run();
}

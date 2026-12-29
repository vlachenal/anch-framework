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
#include "program.hpp"

#include <algorithm>
#include <string>
#include <utility>

using anch::val::detail::regex::Instruction;
using anch::val::detail::regex::Node;
using anch::val::detail::regex::Operation;
using anch::val::detail::regex::Part;
using anch::val::detail::regex::Program;
using anch::val::detail::regex::Range;
using anch::val::detail::regex::Ranges;
using anch::val::detail::regex::Set;
using anch::val::detail::regex::Tree;

namespace {

  /*!
   * Check if a node can only be found at the first position of a search
   *
   * \param node the node
   * \param forward the direction of the search
   *
   * \return \c true when it starts with \c ^ (when it ends with \c $ in the other direction)
   */
  bool
  isAnchored(const Node& node, bool forward) {
    switch(node.type) {
    case Node::Type::TEXT_START:
      return forward;
    case Node::Type::TEXT_END:
      return !forward;
    case Node::Type::SEQUENCE:
      return !node.children.empty() && isAnchored(forward ? node.children.front() : node.children.back(), forward);
    case Node::Type::CHOICE:
      return std::ranges::all_of(node.children, [forward](const Node& child) { return isAnchored(child, forward); });
    case Node::Type::REPEAT:
      return node.min > 0 && isAnchored(node.children.front(), forward);
    default:
      return false;
    }
  }

  /*!
   * \brief Compiler of a syntax tree
   */
  class Compiler {
  private:
    // Attributes +
    /*! Pattern */
    std::string_view _pattern;

    /*! Program */
    Program _program;

    /*! Nodes of the lookarounds */
    std::vector<const Node*> _lookarounds;
    // Attributes -

  public:
    // Constructors +
    /*!
     * Compiler of a pattern
     *
     * \param pattern the pattern
     */
    explicit Compiler(std::string_view pattern): _pattern(pattern), _program(), _lookarounds() {
      // Nothing to do
    }
    // Constructors -

    // Methods +
    /*!
     * Compile the pattern
     *
     * \param tree its syntax tree
     *
     * \return the program
     */
    Program
    compile(const Tree& tree) {
      for(const Ranges& ranges : tree.sets) {
	addSet(ranges);
      }
      _program.pattern = addPart(tree.root, true);
      for(std::size_t i = 0 ; i < _lookarounds.size() ; ++i) { // their contents can add other ones
	const Node& node = *_lookarounds[i];
	_program.lookarounds.push_back(addPart(node.children.front(), node.behind));
	_program.lookarounds.back().negative = node.negative;
      }
      return std::move(_program);
    }

  private:
    /*! Add a set of characters */
    void
    addSet(const Ranges& ranges) {
      Set set{.ascii = {}, .begin = static_cast<uint32_t>(_program.ranges.size()), .end = 0};
      for(const Range& range : ranges) {
	for(char32_t c = range.first ; c <= std::min(range.last, U'\x7F') ; ++c) {
	  set.ascii[c / 64] |= uint64_t{1} << (c % 64);
	}
	if(range.last > 0x7F) {
	  _program.ranges.push_back(range);
	}
      }
      set.end = static_cast<uint32_t>(_program.ranges.size());
      _program.sets.push_back(set);
    }

    /*! Add the pattern or the content of a lookaround */
    Part
    addPart(const Node& node, bool forward) {
      const Part res{.start = next(), .forward = forward, .anchored = isAnchored(node, forward)};
      add(node, forward);
      add(Operation::MATCH);
      return res;
    }

    /*! Index of the next instruction */
    uint32_t
    next() const noexcept {
      return static_cast<uint32_t>(_program.instructions.size());
    }

    /*! Add an instruction and get its index */
    uint32_t
    add(Operation operation, uint32_t first = 0, uint32_t second = 0) {
      if(_program.instructions.size() == anch::val::detail::regex::MAX_INSTRUCTIONS) {
	anch::val::detail::regex::refuse(_pattern, "more than " + std::to_string(anch::val::detail::regex::MAX_INSTRUCTIONS)
					 + " instructions");
      }
      _program.instructions.push_back({.operation = operation, .first = first, .second = second});
      return next() - 1;
    }

    /*! Add a node ; the last nodes are the first ones when the text is read from its end */
    void
    add(const Node& node, bool forward) {
      switch(node.type) {
      case Node::Type::CHARACTER:
	add(Operation::CHARACTER, node.character);
	break;
      case Node::Type::SET:
	add(Operation::SET, node.set);
	break;
      case Node::Type::SEQUENCE:
	for(std::size_t i = 0 ; i < node.children.size() ; ++i) {
	  add(node.children[forward ? i : node.children.size() - 1 - i], forward);
	}
	break;
      case Node::Type::CHOICE:
	addChoice(node, forward);
	break;
      case Node::Type::REPEAT:
	addRepeat(node, forward);
	break;
      case Node::Type::LOOKAROUND:
	add(Operation::LOOKAROUND, lookaround(node));
	break;
      case Node::Type::TEXT_START:
	add(Operation::TEXT_START);
	break;
      case Node::Type::TEXT_END:
	add(Operation::TEXT_END);
	break;
      case Node::Type::WORD_BOUNDARY:
	add(Operation::WORD_BOUNDARY);
	break;
      case Node::Type::NOT_WORD_BOUNDARY:
	add(Operation::NOT_WORD_BOUNDARY);
	break;
      }
    }

    /*! Add a choice: each fork continues with a child and with the next fork, or with the last child */
    void
    addChoice(const Node& node, bool forward) {
      std::vector<uint32_t> jumps;
      for(std::size_t i = 0 ; i + 1 < node.children.size() ; ++i) {
	const uint32_t fork = add(Operation::FORK, next() + 1);
	add(node.children[i], forward);
	jumps.push_back(add(Operation::JUMP));
	_program.instructions[fork].second = next();
      }
      add(node.children.back(), forward);
      for(const uint32_t jump : jumps) {
	_program.instructions[jump].first = next();
      }
    }

    /*! Add a child as many times as needed, only once when it has no instruction */
    void
    addRepeat(const Node& node, bool forward) {
      const Node& child = node.children.front();
      uint32_t start = next(); // of the last child
      const auto addChild = [this, &child, &start, forward]() {
	start = next();
	add(child, forward);
	return next() != start;
      };
      for(uint32_t i = 0 ; i < node.min ; ++i) {
	if(!addChild()) {
	  return;
	}
      }
      std::vector<uint32_t> forks; // instructions which leave the repetition
      const bool unbounded = node.max == anch::val::detail::regex::UNBOUNDED;
      const uint32_t max = unbounded ? std::max(node.min, 1U) : node.max;
      for(uint32_t i = node.min ; i < max ; ++i) {
	forks.push_back(add(Operation::FORK, next() + 1));
	if(!addChild()) {
	  break;
	}
      }
      if(unbounded) {
	forks.push_back(add(Operation::FORK, start)); // the last child again
      }
      for(const uint32_t fork : forks) {
	_program.instructions[fork].second = next();
      }
    }

    /*! Get the index of a lookaround ; it is evaluated once when it is repeated */
    uint32_t
    lookaround(const Node& node) {
      const auto found = std::ranges::find(_lookarounds, &node);
      if(found != _lookarounds.end()) {
	return static_cast<uint32_t>(found - _lookarounds.begin());
      }
      if(_lookarounds.size() == anch::val::detail::regex::MAX_LOOKAROUNDS) {
	anch::val::detail::regex::refuse(_pattern, "more than " + std::to_string(anch::val::detail::regex::MAX_LOOKAROUNDS)
					 + " lookahead and lookbehind assertions");
      }
      _lookarounds.push_back(&node);
      return static_cast<uint32_t>(_lookarounds.size() - 1);
    }
    // Methods -

  };

}

Program
anch::val::detail::regex::compile(std::string_view pattern) {
  return Compiler(pattern).compile(anch::val::detail::regex::parse(pattern));
}

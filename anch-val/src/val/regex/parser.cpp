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
#include "val/detail/regex/parser.hpp"

#include <algorithm>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>

using anch::val::detail::regex::Character;
using anch::val::detail::regex::Node;
using anch::val::detail::regex::Range;
using anch::val::detail::regex::Ranges;
using anch::val::detail::regex::Tree;

namespace {

  /*! \c \\d */
  Ranges
  digits() {
    return {{'0', '9'}};
  }

  /*! \c \\w */
  Ranges
  words() {
    return {{'0', '9'}, {'A', 'Z'}, {'_', '_'}, {'a', 'z'}};
  }

  /*! \c \\s : white spaces and line terminators */
  Ranges
  spaces() {
    return {{'\t', '\r'}, {' ', ' '}, {0xA0, 0xA0}, {0x1680, 0x1680}, {0x2000, 0x200A}, {0x2028, 0x2029}, {0x202F, 0x202F},
	    {0x205F, 0x205F}, {0x3000, 0x3000}, {0xFEFF, 0xFEFF}};
  }

  /*! Line terminators: the characters which \c . does not match */
  Ranges
  lineTerminators() {
    return {{'\n', '\n'}, {'\r', '\r'}, {0x2028, 0x2029}};
  }

  /*! Decimal digit */
  constexpr bool
  isDigit(char32_t c) noexcept {
    return c >= '0' && c <= '9';
  }

  /*! ASCII letter */
  constexpr bool
  isLetter(char32_t c) noexcept {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
  }

  /*!
   * \brief Reader of a pattern
   */
  class Parser {
  private:
    /*! One character, or one character among some ranges */
    using Characters = std::variant<char32_t, Ranges>;

    /*! Minimum and maximum numbers of times */
    struct Quantifier {
      uint32_t min;
      uint32_t max;
    };

    // Attributes +
    /*! Pattern */
    std::string_view _pattern;

    /*! Characters of the pattern */
    std::u32string _characters;

    /*! Index of the next character */
    std::size_t _position;

    /*! Number of groups around the next character */
    std::size_t _depth;

    /*! Sets of characters */
    std::vector<Ranges> _sets;
    // Attributes -

  public:
    // Constructors +
    /*!
     * Decode the characters of a pattern
     *
     * \param pattern the pattern
     */
    explicit Parser(std::string_view pattern): _pattern(pattern), _characters(), _position(0), _depth(0), _sets() {
      for(std::size_t i = 0 ; i < pattern.size() ;) {
	const Character character = anch::val::detail::regex::decode(pattern, i);
	if(!character.valid()) {
	  anch::val::detail::regex::refuse(pattern, "invalid UTF-8 character");
	}
	if(_characters.size() == anch::val::detail::regex::MAX_CHARACTERS) {
	  anch::val::detail::regex::refuse(pattern, "more than " + std::to_string(anch::val::detail::regex::MAX_CHARACTERS)
					   + " characters");
	}
	_characters += character.code;
	i += character.size;
      }
    }
    // Constructors -

    // Methods +
    /*!
     * Read the pattern
     *
     * \return its syntax tree
     */
    Tree
    parse() {
      Node root = choice();
      if(!atEnd()) {
	fail("unmatched ')'");
      }
      return {.root = std::move(root), .sets = std::move(_sets)};
    }

  private:
    // Characters +
    /*!
     * Refuse the pattern because of its next character, or of a previous one
     *
     * \param reason the reason
     * \param back the number of characters before the next one
     */
    [[noreturn]] void
    fail(std::string_view reason, std::size_t back = 0) const {
      anch::val::detail::regex::refuse(_pattern, std::string(reason) + " (character " + std::to_string(_position - back + 1)
				       + ')');
    }

    bool
    atEnd() const noexcept {
      return _position == _characters.size();
    }

    /*! Next character, or a following one ; \c '\\0' after the end */
    char32_t
    peek(std::size_t offset = 0) const noexcept {
      return (_position + offset < _characters.size()) ? _characters[_position + offset] : U'\0';
    }

    /*! Skip the next character when it is the expected one */
    bool
    consume(char32_t expected) noexcept {
      const bool res = !atEnd() && peek() == expected;
      _position += res ? 1U : 0U;
      return res;
    }
    // Characters -

    // Groups +
    /*! Read sequences separated by \c | */
    Node
    choice() {
      std::vector<Node> choices;
      do {
	Node sequence{.type = Node::Type::SEQUENCE};
	while(!atEnd() && peek() != '|' && peek() != ')') {
	  if(Node node = term() ; !isEmpty(node)) {
	    sequence.children.push_back(std::move(node));
	  }
	}
	choices.push_back((sequence.children.size() == 1) ? std::move(sequence.children.front()) : std::move(sequence));
      } while(consume('|'));
      if(choices.size() == 1) {
	return std::move(choices.front());
      }
      return {.type = Node::Type::CHOICE, .children = std::move(choices)};
    }

    /*! Read the characters, the condition or the group which starts with the next character, and its quantifier */
    Node
    term() {
      const std::size_t start = _position;
      const char32_t c = _characters[_position++];
      switch(c) {
      case '^':
	return {.type = Node::Type::TEXT_START};
      case '$':
	return {.type = Node::Type::TEXT_END};
      case '(':
	return group();
      case '[':
	return repeat(toNode(characterClass()));
      case '.':
	return repeat(toNode(anch::val::detail::regex::complement(lineTerminators())));
      case '\\':
	if(consume('b')) {
	  return {.type = Node::Type::WORD_BOUNDARY};
	}
	if(consume('B')) {
	  return {.type = Node::Type::NOT_WORD_BOUNDARY};
	}
	return repeat(toNode(escape(false)));
      case '*': case '+': case '?': case '{':
	_position = start;
	if(quantifier()) {
	  fail("nothing to repeat", _position - start);
	}
	if(peek(1) == ',' && isDigit(peek(2))) { // a{,3} of other languages, ordinary characters in ECMAScript
	  fail("quantifier without minimum");
	}
	++_position; // ordinary '{'
	[[fallthrough]];
      default:
	return repeat({.type = Node::Type::CHARACTER, .character = c});
      }
    }

    /*! Read a group, after its \c ( , and its quantifier */
    Node
    group() {
      Node lookaround{.type = Node::Type::LOOKAROUND};
      bool condition = false;
      if(consume('?')) {
	const bool named = consume('<');
	lookaround.behind = named && (peek() == '=' || peek() == '!');
	if(named && !lookaround.behind) {
	  groupName();
	} else if(consume('=') || consume('!')) {
	  condition = true;
	  lookaround.negative = _characters[_position - 1] == '!';
	} else if(!consume(':')) {
	  fail("this type of group is not supported", 2);
	}
      }
      if(++_depth > anch::val::detail::regex::MAX_NESTED_GROUPS) {
	fail("more than " + std::to_string(anch::val::detail::regex::MAX_NESTED_GROUPS) + " nested groups");
      }
      Node content = choice();
      if(!consume(')')) {
	fail("missing ')'");
      }
      --_depth;
      if(!condition) {
	return repeat(std::move(content));
      }
      lookaround.children.push_back(std::move(content));
      if(lookaround.behind) { // it cannot be repeated
	return lookaround;
      }
      return repeat(std::move(lookaround));
    }

    /*! Read the name of a group, after its \c < : the captured text is not used */
    void
    groupName() {
      const std::size_t start = _position;
      const auto isValid = [this, start](char32_t c) {
	return isLetter(c) || c == '_' || c == '$' || c > 0x7F || (isDigit(c) && _position != start);
      };
      while(isValid(peek())) {
	++_position;
      }
      if(_position == start || !consume('>')) {
	fail("invalid group name");
      }
    }
    // Groups -

    // Quantifiers +
    /*! Check if a node has no effect: \c () */
    static bool
    isEmpty(const Node& node) noexcept {
      return node.type == Node::Type::SEQUENCE && node.children.empty();
    }

    /*! Read the quantifier of a node, if there is one */
    Node
    repeat(Node node) {
      const std::optional<Quantifier> found = quantifier();
      if(!found || isEmpty(node) || (found->min == 1 && found->max == 1)) {
	return node;
      }
      if(found->max == 0) {
	return {.type = Node::Type::SEQUENCE};
      }
      Node res{.type = Node::Type::REPEAT, .min = found->min, .max = found->max};
      res.children.push_back(std::move(node));
      return res;
    }

    /*! Read a quantifier ; braces which are not a quantifier are ordinary characters */
    std::optional<Quantifier>
    quantifier() {
      Quantifier res{.min = 0, .max = anch::val::detail::regex::UNBOUNDED};
      if(consume('+')) {
	res.min = 1;
      } else if(consume('?')) {
	res.max = 1;
      } else if(!consume('*') && !interval(res)) {
	return std::nullopt;
      }
      consume('?'); // lazy quantifier: the same texts match
      return res;
    }

    /*! Read \c {n} , \c {n,} or \c {n,m} */
    bool
    interval(Quantifier& res) {
      const std::size_t start = _position;
      if(consume('{')) {
	if(const std::optional<uint32_t> min = number()) {
	  res.min = *min;
	  res.max = consume(',') ? number().value_or(anch::val::detail::regex::UNBOUNDED) : *min;
	  if(consume('}')) {
	    if(res.min > res.max) {
	      fail("the numbers of the quantifier are out of order", _position - start);
	    }
	    return true;
	  }
	}
      }
      _position = start;
      return false;
    }

    /*! Read a decimal number ; the greatest ones are limited, as the size of a pattern is limited too */
    std::optional<uint32_t>
    number() {
      constexpr uint32_t MAX = 1'000'000'000;
      if(!isDigit(peek())) {
	return std::nullopt;
      }
      uint64_t res = 0;
      for(; isDigit(peek()) ; ++_position) {
	res = std::min<uint64_t>(res * 10 + (peek() - '0'), MAX);
      }
      return static_cast<uint32_t>(res);
    }
    // Quantifiers -

    // Classes and escape sequences +
    /*! Get the node of some characters */
    Node
    toNode(Characters characters) {
      if(const char32_t* const character = std::get_if<char32_t>(&characters)) {
	return {.type = Node::Type::CHARACTER, .character = *character};
      }
      _sets.push_back(std::get<Ranges>(std::move(characters)));
      return {.type = Node::Type::SET, .set = static_cast<uint32_t>(_sets.size() - 1)};
    }

    /*! Add characters to ranges */
    static void
    add(Ranges& ranges, const Characters& characters) {
      if(const char32_t* const character = std::get_if<char32_t>(&characters)) {
	ranges.push_back({*character, *character});
      } else {
	const Ranges& others = std::get<Ranges>(characters);
	ranges.insert(ranges.end(), others.begin(), others.end());
      }
    }

    /*! Read a class, after its \c [ */
    Ranges
    characterClass() {
      const bool negative = consume('^');
      Ranges ranges;
      while(!consume(']')) {
	const std::size_t start = _position;
	const Characters first = classMember();
	if(peek() != '-' || peek(1) == ']') {
	  add(ranges, first);
	  continue;
	}
	++_position; // '-'
	const Characters last = classMember();
	const char32_t* const from = std::get_if<char32_t>(&first);
	const char32_t* const to = std::get_if<char32_t>(&last);
	if(from == nullptr || to == nullptr) { // [\w-.]: '-' is an ordinary character
	  add(ranges, first);
	  add(ranges, U'-');
	  add(ranges, last);
	} else if(*from <= *to) {
	  ranges.push_back({*from, *to});
	} else {
	  fail("the characters of the range are out of order", _position - start);
	}
      }
      return negative ? anch::val::detail::regex::complement(std::move(ranges))
	: anch::val::detail::regex::merge(std::move(ranges));
    }

    /*! Read one character, or one escape sequence, of a class */
    Characters
    classMember() {
      if(atEnd()) {
	fail("missing ']'");
      }
      const char32_t c = _characters[_position++];
      if(c == '\\') {
	return escape(true);
      }
      if(c == '[' && peek() == ':') { // [[:alpha:]] of other languages, ordinary characters in ECMAScript
	std::size_t end = 1;
	while(isLetter(peek(end))) {
	  ++end;
	}
	if(end > 1 && peek(end) == ':' && peek(end + 1) == ']') {
	  fail("POSIX classes are not supported", 1);
	}
      }
      return c;
    }

    /*! Read an escape sequence, after its \c \\ */
    Characters
    escape(bool inClass) {
      if(atEnd()) {
	fail("'\\' at the end of the pattern", 1);
      }
      const char32_t c = _characters[_position++];
      switch(c) {
      case 'd':
	return digits();
      case 'D':
	return anch::val::detail::regex::complement(digits());
      case 'w':
	return words();
      case 'W':
	return anch::val::detail::regex::complement(words());
      case 's':
	return spaces();
      case 'S':
	return anch::val::detail::regex::complement(spaces());
      case 'f':
	return U'\f';
      case 'n':
	return U'\n';
      case 'r':
	return U'\r';
      case 't':
	return U'\t';
      case 'v':
	return U'\v';
      case 'c':
	if(!isLetter(peek())) {
	  fail("'\\c' is not followed by a letter", 2);
	}
	return static_cast<char32_t>(_characters[_position++] % 32);
      case 'x':
	return hexadecimal(2);
      case 'u':
	return unicode();
      case '0':
	if(isDigit(peek())) {
	  fail("octal numbers are not supported", 2);
	}
	return U'\0';
      case '1': case '2': case '3': case '4': case '5': case '6': case '7': case '8': case '9': case 'k':
	fail("back references are not supported", 2);
      case 'p': case 'P':
	fail("Unicode properties are not supported", 2);
      case 'b':
	if(inClass) {
	  return U'\b';
	}
	[[fallthrough]];
      default:
	if(isLetter(c)) { // \A, \z, \h of other languages, ordinary letters in ECMAScript
	  fail(std::string("'\\") + static_cast<char>(c) + "' is not an ECMAScript escape sequence", 2);
	}
	return c; // the character itself, even if it does not need an escape sequence: \_ \@
      }
    }

    /*! Read the hexadecimal digits of an escape sequence */
    char32_t
    hexadecimal(std::size_t digits) {
      char32_t res = 0;
      for(std::size_t i = 0 ; i < digits ; ++i) {
	const std::optional<uint32_t> digit = hexadecimalDigit();
	if(!digit) {
	  fail("missing hexadecimal digit");
	}
	res = res * 16 + *digit;
      }
      return res;
    }

    /*! Read an hexadecimal digit, if there is one */
    std::optional<uint32_t>
    hexadecimalDigit() {
      const char32_t c = peek();
      const std::optional<uint32_t> res = isDigit(c) ? std::optional(c - U'0')
	: (c >= 'a' && c <= 'f') ? std::optional(c - U'a' + 10)
	: (c >= 'A' && c <= 'F') ? std::optional(c - U'A' + 10)
	: std::nullopt;
      _position += res ? 1U : 0U;
      return res;
    }

    /*! Read \c \\u0061 , \c \\u{61} or \c \\ud83d\\ude00 , after its \c u */
    char32_t
    unicode() {
      if(consume('{')) {
	char32_t res = hexadecimal(1);
	while(const std::optional<uint32_t> digit = hexadecimalDigit()) {
	  res = std::min(res * 16 + *digit, anch::val::detail::regex::LAST_CHARACTER + 1);
	}
	if(!consume('}')) {
	  fail("missing '}'");
	}
	if(res > anch::val::detail::regex::LAST_CHARACTER) {
	  fail("the number is greater than 10FFFF", 1);
	}
	return res;
      }
      const char32_t res = hexadecimal(4);
      if(res >= 0xD800 && res <= 0xDBFF && peek() == '\\' && peek(1) == 'u') { // UTF-16 surrogates pair
	const std::size_t start = _position;
	_position += 2;
	if(peek() != '{') {
	  const char32_t low = hexadecimal(4);
	  if(low >= 0xDC00 && low <= 0xDFFF) {
	    return 0x10000 + ((res - 0xD800) << 10U) + (low - 0xDC00);
	  }
	}
	_position = start; // surrogate alone: it is not in an UTF-8 text
      }
      return res;
    }
    // Classes and escape sequences -
    // Methods -

  };

}

void
anch::val::detail::regex::refuse(std::string_view pattern, std::string_view reason) {
  constexpr std::size_t MAX_SIZE = 200;
  constexpr std::string_view DIGITS = "0123456789abcdef";
  std::size_t size = std::min(pattern.size(), MAX_SIZE);
  while(size > 0 && size < pattern.size() && !anch::val::detail::regex::decodeBefore(pattern, size).valid()) {
    --size; // the last character is not cut
  }
  std::string text;
  for(const char c : pattern.substr(0, size)) {
    const uint32_t byte = static_cast<unsigned char>(c);
    if(byte < 0x20 || byte == 0x7F) { // the message would end at a '\0' character
      text.append("\\x").append({DIGITS[byte / 16], DIGITS[byte % 16]});
    } else {
      text += c;
    }
  }
  text += (size < pattern.size()) ? "...': " : "': ";
  throw std::invalid_argument("Pattern '" + text + std::string(reason));
}

Tree
anch::val::detail::regex::parse(std::string_view pattern) {
  return Parser(pattern).parse();
}

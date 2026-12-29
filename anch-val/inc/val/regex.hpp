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

#include "anch-val-export.hpp"

#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>
#include <string_view>


namespace anch::val::detail::regex {

  struct Program;

}  // anch::val::detail::regex

namespace anch::val {

  /*!
   * \brief ECMAScript regular expression, searched without backtracking
   *
   * It is the language of the patterns of JSON Schema and OpenAPI: ECMA-262 regular expressions with the \c u flag. The
   * pattern is searched in the text: use \c ^ and \c $ to match the whole text. The pattern and the text are encoded in
   * UTF-8 and made of characters, not of bytes: <tt>^.$</tt> matches \c é . In a text, a byte which is not part of a
   * valid sequence is read as the character U+FFFD.\n
   * \n
   * Untrusted texts and patterns: the search follows all the paths of the pattern at the same time. Its time is at most
   * proportional to the size of the text multiplied by the size of the pattern: <tt>^(a+)+$</tt> , whose time can be
   * exponential with \c std::regex , is searched as fast as <tt>^a+$</tt> . A deadline can be given for large patterns
   * searched in large texts. A search needs 16 bytes of memory by instruction of the pattern, and one bit by byte of the
   * text for each lookahead and lookbehind assertion.\n
   * \n
   * Supported syntax:
   *  - characters: \c . (all but line terminators), classes ( <tt>[a-z]</tt> , <tt>[^a-z]</tt> ), \c \\d , \c \\D ,
   *    \c \\w , \c \\W , \c \\s , \c \\S , escape sequences ( \c \\n , \c \\t , \c \\x41 , \c \\u00e9 ,
   *    <tt>\\u{1F600}</tt> , \c \\. , ...) ;
   *  - groups ( <tt>(a)</tt> , <tt>(?:a)</tt> , <tt>(?\<name\>a)</tt> ) and choices ( <tt>a|b</tt> ) ;
   *  - quantifiers: \c * , \c + , \c ? , <tt>{2}</tt> , <tt>{2,}</tt> , <tt>{2,5}</tt> , and the lazy ones ;
   *  - conditions: \c ^ , \c $ , \c \\b , \c \\B , lookahead ( <tt>(?=a)</tt> , <tt>(?!a)</tt> ) and lookbehind
   *    ( <tt>(?\<=a)</tt> , <tt>(?\<!a)</tt> ) assertions ;
   *  - writings which the \c u flag refuses, but which are usual in the patterns of API descriptions: useless escape
   *    sequences ( \c \\_ , \c \\\@ ), \c { , \c } and \c ] as ordinary characters, <tt>[\\w-.]</tt> .
   *
   * Refused patterns:
   *  - Unicode properties ( <tt>\\p{L}</tt> ), back references ( \c \\1 ), flags ( <tt>(?i)</tt> ) ;
   *  - writings of other languages, which ECMAScript reads as ordinary characters: \c \\A , \c \\z , \c \\h ,
   *    <tt>[[:alpha:]]</tt> , <tt>a{,3}</tt> ;
   *  - more than 65,536 characters, 100 nested groups, 32 lookahead and lookbehind assertions or 50,000 instructions (a
   *    repeated element counts several times: 100 instructions for <tt>a{100}</tt> ).
   *
   * An object is never modified: it can be used by several threads. Copies share the same compiled pattern.
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  class ANCH_VAL_EXPORT Regex {

    // Attributes +
  private:
    /*! Compiled pattern */
    std::shared_ptr<const anch::val::detail::regex::Program> _program;
    // Attributes -

    // Constructors +
  public:
    /*!
     * Compile a pattern
     *
     * \param pattern the pattern
     *
     * \throw std::invalid_argument invalid or refused pattern (the message gives the reason and the character)
     */
    explicit Regex(std::string_view pattern);
    // Constructors -

    // Accessors +
  public:
    /*!
     * Memory used by the compiled pattern, which can be much larger than its text: 12 KB for \c a{1000}
     *
     * \return the approximate size in bytes
     */
    std::size_t memory() const noexcept;
    // Accessors -

    // Methods +
  public:
    /*!
     * Search the pattern in a text
     *
     * \param text the text
     *
     * \return \c true when the pattern is found
     */
    bool search(std::string_view text) const;

    /*!
     * Search the pattern in a text, until a deadline. The clock is read from time to time: a search which takes less
     * than 100 microseconds or so is not stopped, even after the deadline.
     *
     * \param text the text
     * \param deadline the time when the search is stopped
     *
     * \return \c true when the pattern is found, no value when the search has been stopped
     */
    std::optional<bool> search(std::string_view text, std::chrono::steady_clock::time_point deadline) const;
    // Methods -

  };

}  // anch::val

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

// Tokens of a YAML text: separations, indicators, positions (internal to anch-yaml)

#include <cstddef>
#include <string_view>

#include "yaml/detail/chars.hpp"
#include "yaml/mappingError.hpp"

namespace anch::yaml::detail {

  /*!
   * \brief Separation before a token: white spaces, comments and line breaks
   */
  struct Gap {
    /*! The token is the first one of its line */
    bool newline = false;
    /*! There is at least a white space or a line break (the beginning of the text is the beginning of a line) */
    bool blank = false;
    /*! There is a tabulation before the token, on its line */
    bool tab = false;
    /*! Spaces at the beginning of the line of the token ( \c newline only) */
    std::ptrdiff_t indent = 0;
  };

  /*!
   * \brief Position in a YAML text, and what is around it
   *
   * Columns are counted in bytes, from \c 0 : they are compared for the indentation only, which is made of spaces.
   */
  class Scanner {

    // Attributes +
  private:
    /*! Beginning of the text */
    const char* _begin;
    /*! End of the text */
    const char* _end;
    /*! Current position */
    const char* _current;
    /*! Beginning of the current line */
    const char* _line;
    /*! Position after the last separation */
    const char* _gapEnd;
    /*! Last separation */
    anch::yaml::detail::Gap _gap;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Scanner constructor
     *
     * \param text the text
     */
    explicit Scanner(std::string_view text) noexcept;
    // Constructors -

    // Position +
  public:
    /*!
     * Text getter
     *
     * \return the whole text
     */
    std::string_view text() const noexcept { return std::string_view(_begin, _end); }

    /*!
     * End of the text getter
     *
     * \return the end of the text
     */
    const char* end() const noexcept { return _end; }

    /*!
     * Current position getter
     *
     * \return the position
     */
    const char* current() const noexcept { return _current; }

    /*!
     * Number of bytes before a position
     *
     * \param position the position
     *
     * \return the offset
     */
    std::size_t offset(const char* position) const noexcept { return static_cast<std::size_t>(position - _begin); }

    /*!
     * Number of bytes before the current position
     *
     * \return the offset
     */
    std::size_t offset() const noexcept { return offset(_current); }

    /*!
     * Column of the current position
     *
     * \return the column
     */
    std::ptrdiff_t column() const noexcept { return _current - _line; }

    /*!
     * Check if the end of the text is reached
     *
     * \return \c true at the end
     */
    bool finished() const noexcept { return _current == _end; }

    /*!
     * Current character getter
     *
     * \return the character, \c '\0' at the end of the text (refused in a text)
     */
    char peek() const noexcept { return finished() ? '\0' : *_current; }

    /*!
     * Move forward on the current line
     *
     * \param position the new position
     */
    void move(const char* position) noexcept { _current = position; }

    /*!
     * Move forward to another line
     *
     * \param position the new position
     * \param line the beginning of its line
     */
    void move(const char* position, const char* line) noexcept {
      _current = position;
      _line = line;
    }

    /*!
     * Move forward on the current line
     *
     * \param count the number of bytes
     */
    void advance(std::size_t count) noexcept { _current += count; }
    // Position -

    // Separations +
  public:
    /*!
     * Skip the separation before the next token. Nothing is done when it has already been skipped: the separation is
     * the same one.
     *
     * \return the separation
     */
    const anch::yaml::detail::Gap& skip() noexcept;

    /*!
     * Last separation getter
     *
     * \return the separation
     */
    const anch::yaml::detail::Gap& gap() const noexcept { return _gap; }

    /*!
     * Skip the white spaces of the current line
     */
    void skipBlanks() noexcept { _current = afterBlanks(_current, _end); }

    /*!
     * Skip the end of the current line, its line break excluded
     */
    void skipLine() noexcept { _current = find<'\n', '\r'>(_current, _end); }

    /*!
     * Skip a byte order mark at the beginning of the current line
     *
     * \return \c true when there was one
     */
    bool skipByteOrderMark() noexcept;

    /*!
     * Check that there is nothing but a comment until the end of the current line
     *
     * \param what the previous token, for the error message
     *
     * \throw anch::yaml::MappingError on other content
     */
    void checkLineEnd(std::string_view what) const;
    // Separations -

    // Indicators +
  public:
    /*!
     * Check if a character is separated from the next one: white space, line break or end of the text (or, in a flow
     * collection, one of its indicators). \c - , \c ? and \c : are indicators in this case only.
     *
     * \param position the position of the character
     * \param flow \c true in a flow collection
     *
     * \return \c true when it is separated
     */
    bool separated(const char* position, bool flow = false) const noexcept {
      ++position;
      return position == _end || is(*position, BLANK | BREAK | (flow ? FLOW : 0U));
    }

    /*!
     * Check if the current character is an indicator: \c - , \c ? or \c :
     *
     * \param c the indicator
     * \param flow \c true in a flow collection
     *
     * \return \c true when the character is this indicator
     */
    bool indicator(char c, bool flow = false) const noexcept { return peek() == c && separated(_current, flow); }

    /*!
     * Check if the token which has just been read is the name of a field: \c : is after it, on the same line
     *
     * \return \c true for a field
     */
    bool key() const noexcept;

    /*!
     * Check if the token which has just been read in a flow collection is the name of a field
     *
     * \param quoted \c true when it is between quotes or brackets: \c : has not to be separated from the value
     *
     * \return \c true for a field
     */
    bool flowKey(bool quoted) const noexcept;

    /*!
     * Check if there is a document marker at the beginning of a line: \c --- or \c ...
     *
     * \param line the beginning of the line
     *
     * \return \c true for a marker
     */
    bool marker(const char* line) const noexcept { return marker(line, '-') || marker(line, '.'); }

    /*!
     * Check if there is a document marker at the current position
     *
     * \return \c true for a marker
     */
    bool marker() const noexcept { return _current == _line && marker(_current); }

    /*!
     * Check if there is a document marker at the current position
     *
     * \param c the character of the marker: \c - or \c .
     *
     * \return \c true for this marker
     */
    bool marker(char c) const noexcept { return _current == _line && marker(_current, c); }
    // Indicators -

    // Errors +
  public:
    /*!
     * Raise a syntax error at the current position
     *
     * \param message the message
     *
     * \throw anch::yaml::MappingError always
     */
    [[noreturn]] void fail(std::string_view message) const;

    /*!
     * Raise an error
     *
     * \param message the message
     * \param offset the number of bytes before the position of the error
     * \param code the error code
     *
     * \throw anch::yaml::MappingError always
     */
    [[noreturn]] void fail(std::string_view message, std::size_t offset,
			   anch::yaml::ErrorCode code = anch::yaml::ErrorCode::INVALID_FORMAT) const;
    // Errors -

  private:
    /*!
     * Check if there is a document marker at the beginning of a line
     *
     * \param line the beginning of the line
     * \param c the character of the marker
     *
     * \return \c true for this marker
     */
    bool marker(const char* line, char c) const noexcept;

  };

}  // anch::yaml::detail

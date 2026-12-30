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

// Texts of the scalars of a YAML text (internal to anch-yaml)

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "yaml/detail/scanner.hpp"

namespace anch::yaml::detail {

  /*!
   * \brief Text of a scalar: line breaks are folded, escape sequences are decoded
   */
  struct Text {
    /*! Text: view on the document, or on the buffer of the reader ( \c copied ) */
    std::string_view view = "";
    /*! Offset of the first character (quote or block indicator included) */
    std::size_t offset = 0;
    /*! The text is in the buffer of the reader: it is valid until the next scalar */
    bool copied = false;
    /*! The scalar is neither quoted nor a block: its type depends on its text */
    bool plain = false;
    /*! The scalar is on several lines */
    bool multiline = false;
  };

  /*!
   * \brief Reader of the scalars
   *
   * Texts are views on the document when nothing has to be decoded.\n
   * The indentation given to the methods is the column of the parent collection ( \c -1 for the root node): the other
   * lines of a scalar are more indented.
   */
  class ScalarReader {

    /*!
     * \brief Line which follows the line breaks of a scalar
     */
    struct Line {
      /*! Number of line breaks before the line: blank lines are skipped */
      std::size_t breaks;
      /*! Beginning of the line */
      const char* begin;
      /*! End of its indentation (spaces) */
      const char* indent;
      /*! First character which is not a white space */
      const char* text;
      /*! Tabulation in the indentation of a skipped line, \c nullptr when there is none */
      const char* tab;
    };

    // Attributes +
  private:
    /*! Text of the document */
    anch::yaml::detail::Scanner& _scanner;
    /*! Decoded text of the last scalar */
    std::string _buffer;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref ScalarReader constructor
     *
     * \param scanner the text of the document
     */
    explicit ScalarReader(anch::yaml::detail::Scanner& scanner);

    ScalarReader(const ScalarReader&) = delete;
    // Constructors -

    // Methods +
  public:
    /*!
     * Read the first line of a plain scalar: this line only can be the name of a field
     *
     * \param flow \c true in a flow collection
     *
     * \return the text
     *
     * \throw anch::yaml::MappingError when a plain scalar can not begin with the current character
     */
    anch::yaml::detail::Text plain(bool flow);

    /*!
     * Read the next lines of a plain scalar
     *
     * \param text the text of the first line, completed
     * \param indent the indentation of the parent collection
     * \param flow \c true in a flow collection
     *
     * \throw anch::yaml::MappingError on invalid indentation
     */
    void continuePlain(anch::yaml::detail::Text& text, std::ptrdiff_t indent, bool flow);

    /*!
     * Read a single or double quoted scalar
     *
     * \param indent the indentation of the parent collection
     *
     * \return the text
     *
     * \throw anch::yaml::MappingError on invalid indentation or escape sequence, or when the last quote is missing
     */
    anch::yaml::detail::Text quoted(std::ptrdiff_t indent);

    /*!
     * Read a block scalar: \c | or \c >
     *
     * \param indent the indentation of the parent collection
     *
     * \return the text
     *
     * \throw anch::yaml::MappingError on invalid header or indentation
     */
    anch::yaml::detail::Text block(std::ptrdiff_t indent);

  private:
    // Lines +
    /*!
     * Skip a line break and the blank lines which follow it
     *
     * \param position the line break
     * \param indent the indentation of the parent collection
     *
     * \return the next line which is not blank
     */
    Line nextLine(const char* position, std::ptrdiff_t indent) const noexcept;

    /*!
     * Add line breaks to the buffer: one is replaced by a space, the first one is removed when there are several
     *
     * \param breaks the number of line breaks
     */
    void fold(std::size_t breaks);
    // Lines -

    // Plain scalars +
    /*!
     * Find the end of a plain scalar on its line
     *
     * \param begin the first character
     * \param flow \c true in a flow collection
     *
     * \return the end, without the white spaces which are before it
     */
    const char* plainEnd(const char* begin, bool flow) const noexcept;
    // Plain scalars -

    // Quoted scalars +
    /*!
     * Read a single quoted scalar
     *
     * \param text the text to complete
     * \param indent the indentation of the parent collection
     */
    void singleQuoted(anch::yaml::detail::Text& text, std::ptrdiff_t indent);

    /*!
     * Read a double quoted scalar
     *
     * \param text the text to complete
     * \param indent the indentation of the parent collection
     */
    void doubleQuoted(anch::yaml::detail::Text& text, std::ptrdiff_t indent);

    /*!
     * Move to the next line of a quoted scalar
     *
     * \param position the line break
     * \param indent the indentation of the parent collection
     *
     * \return the number of line breaks
     */
    std::size_t nextQuotedLine(const char* position, std::ptrdiff_t indent);

    /*!
     * Decode the escape sequence at the current position
     */
    void escape();

    /*!
     * Read the hexadecimal digits of an escape sequence
     *
     * \param digits the number of digits
     * \param offset the offset of the escape sequence
     *
     * \return the value
     */
    uint32_t hexadecimal(std::size_t digits, std::size_t offset);

    /*!
     * Read the hexadecimal digits of a character ( \c \\u or \c \\U ), which can be a pair of UTF-16 surrogates as in
     * JSON
     *
     * \param digits the number of digits
     * \param offset the offset of the escape sequence
     *
     * \return the character
     */
    uint32_t unicode(std::size_t digits, std::size_t offset);
    // Quoted scalars -

    // Block scalars +
    /*!
     * Find the indentation of the lines of a block scalar from its first line
     *
     * \param position the beginning of the line which follows the header
     * \param indent the indentation of the parent collection
     *
     * \return the number of spaces
     */
    std::ptrdiff_t blockIndent(const char* position, std::ptrdiff_t indent) const;

    /*!
     * Read the lines of a block scalar in the buffer, without the line breaks which follow the last one
     *
     * \param position the beginning of the line which follows the header
     * \param indent the indentation of the lines
     * \param folded \c true to fold the line breaks
     *
     * \return the number of line breaks after the last line
     */
    std::size_t blockLines(const char* position, std::ptrdiff_t indent, bool folded);
    // Block scalars -
    // Methods -

  };

}  // anch::yaml::detail

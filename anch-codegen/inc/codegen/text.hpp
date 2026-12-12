/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2012 Vincent Lachenal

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

// Internal code generation helpers of the AnCH generators (anch-oas, anch-xsd): not installed, compiled in each
// generator library (hidden symbols).

#include <ostream>
#include <string>
#include <string_view>
#include <vector>

namespace anch::codegen {

  /*!
   * Lines of the Doxygen comments written by \ref anch::codegen::writeDoc
   */
  enum class DocLines {
    /*! Lines are written as they are (Markdown indentation of OpenAPI descriptions) */
    KEEP,
    /*! Spaces at the beginning of the lines are removed (XML Schema documentation) */
    TRIM
  };

  /*!
   * C++ string literal
   *
   * \param value the value
   *
   * \return the escaped and quoted value (no trigraph)
   */
  std::string literal(const std::string& value);

  /*!
   * Text which can be written in a comment
   *
   * \param text the text
   *
   * \return the text without comment end nor trigraph ( \c ??/ at end of line would continue the comment on the
   *         next line, and \c -Wtrigraphs reports every trigraph)
   */
  std::string commentSafe(std::string text);

  /*!
   * Write Doxygen comment
   *
   * \param out the output stream
   * \param indent the indentation
   * \param text the comment (nothing is written when empty)
   * \param lines the lines start treatment
   */
  void writeDoc(std::ostream& out, const std::string& indent, const std::string& text,
		anch::codegen::DocLines lines = anch::codegen::DocLines::KEEP);

  /*!
   * Join strings
   *
   * \param values the strings
   * \param separator the separator
   *
   * \return the joined strings
   */
  std::string join(const std::vector<std::string>& values, std::string_view separator);

  /*!
   * Remove white spaces (space, tabulation, carriage return, line feed) around a value
   *
   * \param value the value
   *
   * \return the value without white spaces around
   */
  std::string trim(const std::string& value);

}

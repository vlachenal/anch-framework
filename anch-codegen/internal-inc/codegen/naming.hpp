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

#include <string>

namespace anch::codegen {

  /*!
   * ASCII letter or digit (independent of the locale)
   *
   * \param c the character
   *
   * \return \c true for \c [A-Za-z0-9]
   */
  bool isAlnum(char c);

  /*!
   * ASCII digit
   *
   * \param c the character
   *
   * \return \c true for \c [0-9]
   */
  bool isDigit(char c);

  /*!
   * ASCII upper case letter
   *
   * \param c the character
   *
   * \return \c true for \c [A-Z]
   */
  bool isUpper(char c);

  /*!
   * ASCII lower case letter
   *
   * \param c the character
   *
   * \return \c true for \c [a-z]
   */
  bool isLower(char c);

  /*!
   * ASCII upper case
   *
   * \param c the character
   *
   * \return the upper case letter, \c c when it is not a lower case letter
   */
  char toUpper(char c);

  /*!
   * C++ keyword
   *
   * \param name the name
   *
   * \return \c true when \c name is a C++ keyword
   */
  bool isKeyword(const std::string& name);

  /*!
   * Object-like macro which can not be used as identifier ( \c NULL , \c errno , \c major , ...)
   *
   * \param name the name
   *
   * \return \c true when \c name is such a macro
   */
  bool isMacro(const std::string& name);

  /*!
   * Type name: split on non alphanumeric characters and capitalize each word ( \c pet-store -> \c PetStore )
   *
   * \param name the schema or property name
   *
   * \return the type name ( \c Model when empty, prefixed by \c M when it starts with a digit)
   */
  std::string pascal(const std::string& name);

  /*!
   * Member name: invalid characters are replaced by \c _ , keywords and macros get a \c _ suffix
   *
   * \param name the property name
   *
   * \return the member name
   */
  std::string memberName(const std::string& name);

  /*!
   * Enumeration value name: upper case words separated by \c _ ( \c in-stock and \c inStock -> \c IN_STOCK )
   *
   * \param value the enumeration value
   *
   * \return the enumeration value name
   */
  std::string enumValueName(const std::string& value);

  /*!
   * Check C++ identifier
   *
   * \param identifier the identifier to check
   *
   * \return \c true when valid, \c false otherwise
   */
  bool isIdentifier(const std::string& identifier);

}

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

#include "anch-json-export.hpp"

#include <string>
#include <string_view>


namespace anch::json {

  /*!
   * Append a text to a JSON document as a JSON string: \c '"' , escaped characters, \c '"' .\n
   * It is made for texts which are written one by one in a reused string, without \ref WriterContext . The result is
   * always a valid JSON string, whatever the text is: each byte which is not in a valid UTF-8 sequence is replaced by
   * the character U+FFFD.
   *
   * \param json the document to append the string to
   * \param text the text
   *
   * \throw std::bad_alloc no memory (a part of the string can have been appended)
   *
   * \since 0.6
   */
  ANCH_JSON_EXPORT void writeString(std::string& json, std::string_view text);

}  // anch::json

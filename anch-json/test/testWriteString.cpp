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
#include "json/writeString.hpp"
#include "json/value.hpp"

#include <string>
#include <string_view>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

namespace {

  /*!
   * Check the JSON string of a text
   *
   * \param text the text
   * \param expected the expected JSON string
   */
  void
  check(std::string_view text, std::string_view expected) {
    std::string json = "[";
    anch::json::writeString(json, text);
    anch::ut::assertThat(json.substr(1) == expected, "{} instead of {}", json.substr(1), expected);
  }

  /*! Escaped characters */
  void
  testEscape() {
    check("", "\"\"");
    check("plain text", "\"plain text\"");
    check("a \"quoted\" word, a \\ and\n\r\t\b\f", R"("a \"quoted\" word, a \\ and\n\r\t\b\f")");
    check(std::string_view("\0\x01\x1f\x7f", 4), "\"\\u0000\\u0001\\u001f\x7f\"");
  }

  /*! UTF-8 texts are left unchanged, invalid bytes are replaced */
  void
  testUtf8() {
    check("\u00e9\u20ac\U0001F600 end", "\"\u00e9\u20ac\U0001F600 end\"");
    check("\xE9t\xE9", "\"\uFFFDt\uFFFD\""); // ISO-8859-1
    check("cut \xE2\x82", "\"cut \uFFFD\uFFFD\""); // sequence cut by the end of the text
    check("\xE2\"\xE2\n", "\"\uFFFD\\\"\uFFFD\\n\""); // sequence cut by an escaped character
    check("\xC0\xAF", "\"\uFFFD\uFFFD\""); // overlong encoding
    check("\xED\xA0\x80", "\"\uFFFD\uFFFD\uFFFD\""); // surrogate
    check("\xF4\x90\x80\x80", "\"\uFFFD\uFFFD\uFFFD\uFFFD\""); // > U+10FFFF
  }

  /*! Every pair of bytes, at each position in the blocks of 8 bytes, gives a string which is read back */
  void
  testRead() {
    for(int first = 0 ; first < 256 ; ++first) {
      for(int second = 0 ; second < 256 ; ++second) {
	std::string text(static_cast<std::size_t>((first + second) % 9), 'x');
	text += static_cast<char>(first);
	text += static_cast<char>(second);
	text += "end of text";
	std::string json;
	anch::json::writeString(json, text);
	const anch::json::Value value = anch::json::parse(json);
	anch::ut::assertThat(value.text() != nullptr, "{} {}: not a string", first, second);
	if(first < 0x80 && second < 0x80) {
	  anch::ut::assertThat(*value.text() == text, "{} {}: other text", first, second);
	}
      }
    }
  }

}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("anch-json-string")
    .description("JSON string of any text")
    .add("string-escape", testEscape)
    .add("string-utf8", testUtf8)
    .add("string-read", testRead);
}

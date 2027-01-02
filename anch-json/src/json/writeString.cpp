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

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "json/writerContext.hpp"
#include "json/detail/escape.hpp"
#include "json/detail/utf8.hpp"

namespace {

  /*! U+FFFD in UTF-8 */
  constexpr std::string_view REPLACEMENT = "\xEF\xBF\xBD";

  /*!
   * Find the first byte which is not ASCII
   *
   * \param iter the first byte
   * \param end the end of the bytes
   *
   * \return the first byte which is not ASCII, \c end when there is none
   */
  const char*
  findNotAscii(const char* iter, const char* end) noexcept {
    constexpr std::uint64_t HIGHS = 0x8080808080808080ULL;
    while(end - iter >= 8) {
      std::uint64_t word;
      std::memcpy(&word, iter, sizeof(word));
      if((word & HIGHS) != 0) {
	break;
      }
      iter += 8;
    }
    while(iter != end && static_cast<unsigned char>(*iter) < 0x80) {
      ++iter;
    }
    return iter;
  }

  /*!
   * Get the length of an UTF-8 sequence
   *
   * \param iter the first byte of the sequence (not ASCII)
   * \param end the end of the bytes
   *
   * \return the length, \c 0 when the sequence is not valid
   */
  std::size_t
  sequenceLength(const char* iter, const char* end) noexcept {
    unsigned char min;
    unsigned char max;
    const std::size_t nbCont = anch::json::detail::utf8Sequence(static_cast<unsigned char>(*iter), min, max);
    if(nbCont == 0 || static_cast<std::size_t>(end - iter) <= nbCont) {
      return 0;
    }
    for(std::size_t i = 1 ; i <= nbCont ; ++i) {
      const unsigned char byte = static_cast<unsigned char>(iter[i]);
      if(byte < min || byte > max) {
	return 0;
      }
      min = 0x80;
      max = 0xBF;
    }
    return nbCont + 1;
  }

  /*!
   * Append characters which do not have to be escaped: invalid bytes are replaced
   *
   * \param json the document
   * \param begin the first byte
   * \param end the end of the bytes
   */
  void
  appendUtf8(std::string& json, const char* begin, const char* end) {
    const char* iter = findNotAscii(begin, end);
    while(iter != end) {
      const std::size_t length = sequenceLength(iter, end);
      if(length == 0) {
	json.append(begin, iter);
	json += REPLACEMENT;
	begin = ++iter;
      } else {
	iter += length;
      }
      iter = findNotAscii(iter, end);
    }
    json.append(begin, end);
  }

}

void
anch::json::writeString(std::string& json, std::string_view text) {
  json += '"';
  const char* begin = text.data();
  const char* const end = begin + text.size();
  for(const char* iter = findEscaped(begin, end) ; iter != end ; iter = findEscaped(begin, end)) {
    appendUtf8(json, begin, iter);
    std::array<char, 6> buffer;
    json += anch::json::detail::escapeSequence(*iter, buffer);
    begin = iter + 1;
  }
  appendUtf8(json, begin, end);
  json += '"';
}

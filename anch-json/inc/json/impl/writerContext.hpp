/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2020 Vincent Lachenal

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

#include <array>
#include <bit>
#include <cstdint>
#include <charconv>
#include <cstring>
#include <ios>
#include <string>
#include <system_error>

#include "json/constants.hpp"

namespace anch::json {

  [[gnu::always_inline]] inline // called for each token: has to be inlined whatever the code size of the unit is
  void
  WriterContext::write(char c) {
    if(_buffered == BUFFER_SIZE) [[unlikely]] {
      flush();
    }
    _buffer[_buffered++] = c;
  }

  inline
  void
  WriterContext::write(std::string_view str) {
    if(str.size() > BUFFER_SIZE - _buffered) [[unlikely]] {
      writeLarge(str);
      return;
    }
    if(!str.empty()) { // memcpy does not accept a null pointer (empty view), even without characters
      std::memcpy(_buffer.data() + _buffered, str.data(), str.size());
      _buffered += str.size();
    }
  }

  template<typename T>
  inline
  void
  WriterContext::writeNumber(T value) {
    char buffer[64]; // enough for any integer or shortest floating point representation
    auto res = std::to_chars(buffer, buffer + sizeof(buffer), value);
    if(res.ec != std::errc()) [[unlikely]] {
      output.setstate(std::ios_base::failbit);
      return;
    }
    write(std::string_view(buffer, static_cast<std::size_t>(res.ptr - buffer)));
  }

  /*! Characters which have to be escaped in JSON strings ('"', '\\' and control characters) */
  inline constexpr std::array<bool,256> ESCAPED_CHARS = []() {
    std::array<bool,256> chars{};
    for(std::size_t i = 0 ; i < 0x20 ; ++i) {
      chars[i] = true;
    }
    chars[static_cast<unsigned char>(anch::json::STRING_DELIMITER)] = true;
    chars[static_cast<unsigned char>('\\')] = true;
    return chars;
  }();

  /*!
   * Find the first character which has to be escaped ( \ref ESCAPED_CHARS ): 8 characters are checked at once on
   * little-endian processors
   *
   * \param iter the first character
   * \param end the end of characters
   *
   * \return the first character to escape, \c end when there is none
   */
  inline
  const char*
  findEscaped(const char* iter, const char* end) noexcept {
    if constexpr (std::endian::native == std::endian::little) {
      constexpr uint64_t ONES = 0x0101010101010101ULL;
      constexpr uint64_t HIGHS = 0x8080808080808080ULL;
      while(end - iter >= 8) {
	uint64_t word;
	std::memcpy(&word, iter, sizeof(word));
	// High bit set for the bytes lower than 0x20, and for the bytes equal to '"' or '\\' (null after XOR).
	// Subtraction borrows come only from these bytes: they can flag following bytes, never a previous one.
	const uint64_t quote = word ^ (ONES * static_cast<unsigned char>(anch::json::STRING_DELIMITER));
	const uint64_t backslash = word ^ (ONES * static_cast<unsigned char>('\\'));
	const uint64_t found = (((word - ONES * 0x20) & ~word) | ((quote - ONES) & ~quote) | ((backslash - ONES) & ~backslash)) & HIGHS;
	if(found != 0) {
	  return iter + (std::countr_zero(found) / 8);
	}
	iter += 8;
      }
    }
    for(; iter != end ; ++iter) {
      if(ESCAPED_CHARS[static_cast<unsigned char>(*iter)]) {
	return iter;
      }
    }
    return end;
  }

  inline
  void
  WriterContext::writeEscaped(std::string_view str) {
    const char* begin = str.data();
    const char* end = begin + str.size();
    for(const char* iter = findEscaped(begin, end) ; iter != end ; iter = findEscaped(iter + 1, end)) {
      write(std::string_view(begin, static_cast<std::size_t>(iter - begin)));
      writeEscapeSequence(*iter);
      begin = iter + 1;
    }
    write(std::string_view(begin, static_cast<std::size_t>(end - begin)));
  }

  inline
  void
  WriterContext::writeString(std::string_view str) {
    write(anch::json::STRING_DELIMITER);
    writeEscaped(str);
    write(anch::json::STRING_DELIMITER);
  }

  inline
  const anch::json::MappingOptions&
  WriterContext::options() const noexcept {
    return _options;
  }

  inline
  void
  WriterContext::writeField(const anch::json::FieldName& field) {
    next();
    write(field.prefix());
    if(_options.prettify_nbs != 0) {
      write(' ');
    }
  }

  inline
  void
  WriterContext::writeField(std::string_view field) {
    next();
    writeString(field);
    write(anch::json::FIELD_VALUE_SEPARATOR);
    if(_options.prettify_nbs != 0) {
      write(' ');
    }
  }

  inline
  bool
  WriterContext::writeNull(const anch::json::FieldName& field) {
    if(_options.serialize_null) {
      writeField(field);
      write(std::string_view("null"));
    }
    return _options.serialize_null;
  }

  inline
  bool
  WriterContext::writeEmptyArray(const anch::json::FieldName& field) {
    if(_options.serialize_empty_col) {
      writeField(field);
      write(anch::json::ARRAY_BEGIN);
      write(anch::json::ARRAY_END);
    }
    return _options.serialize_empty_col;
  }

  inline
  bool
  WriterContext::writeEmptyObject(const anch::json::FieldName& field) {
    if(_options.serialize_empty_col) {
      writeField(field);
      write(anch::json::OBJECT_BEGIN);
      write(anch::json::OBJECT_END);
    }
    return _options.serialize_empty_col;
  }

  inline
  void
  WriterContext::writeRawField(std::string_view field) {
    next();
    write(anch::json::STRING_DELIMITER);
    write(field);
    write(anch::json::STRING_DELIMITER);
    write(anch::json::FIELD_VALUE_SEPARATOR);
    if(_options.prettify_nbs != 0) {
      write(' ');
    }
  }

  inline
  void
  WriterContext::beginArray() {
    write(anch::json::ARRAY_BEGIN);
    _first = true;
    ++_depth;
  }

  inline
  void
  WriterContext::endArray() {
    // Back to the enclosing object or array, which is not empty: this array is one of its values
    _first = false;
    --_depth;
    if(_options.prettify_nbs != 0) {
      indent();
    }
    write(anch::json::ARRAY_END);
  }

  inline
  void
  WriterContext::beginObject() {
    write(anch::json::OBJECT_BEGIN);
    _first = true;
    ++_depth;
  }

  inline
  void
  WriterContext::endObject() {
    // Back to the enclosing object or array, which is not empty: this object is one of its values
    _first = false;
    --_depth;
    if(_options.prettify_nbs != 0) {
      indent();
    }
    write(anch::json::OBJECT_END);
  }

  [[gnu::always_inline]] inline // called for each value: has to be inlined whatever the code size of the unit is
  void
  WriterContext::next() {
    if(!_first) {
      write(anch::json::FIELD_SEPARATOR);
    }
    _first = false;
    if(_options.prettify_nbs != 0) {
      indent();
    }
  }

}

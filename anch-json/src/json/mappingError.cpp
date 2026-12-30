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
#include "json/mappingError.hpp"

#include <sstream>
#include <algorithm>
#include <cstddef>
#include <string>

#include "json/detail/pointer.hpp"
#include "json/detail/utf8.hpp"

using anch::json::MappingError;
using anch::json::ErrorCode;


namespace {

  /*! Number of bytes of the input which are quoted before and after an error */
  constexpr std::size_t QUOTED = 10;

  /*!
   * Append a character of the input to a message.\n
   * The input can be anything, but the message is always valid UTF-8: a byte which is not part of a character is
   * replaced by U+FFFD.
   *
   * \param message the message
   * \param character the character, in the reader buffer
   *
   * \return its number of bytes in the input
   */
  std::size_t
  appendCharacter(std::string& message, const char* character) {
    const std::size_t length = (static_cast<unsigned char>(*character) < 0x80) ? 1 : anch::json::detail::utf8InBuffer(character);
    if(length == 0) {
      message += "\xEF\xBF\xBD";
      return 1;
    }
    message.append(character, length);
    return length;
  }

  /*!
   * Check if the end of a character is not in the reader buffer, which has been filled up to the middle of it
   *
   * \param context the reader context
   * \param index the index of the character in the buffer
   *
   * \return \c true when the character is cut
   */
  bool
  isCut(const anch::json::ReaderContext& context, std::size_t index) {
    const auto lead = static_cast<unsigned char>(context.buffer[index]);
    unsigned char min;
    unsigned char max;
    return lead >= 0x80
      && index + anch::json::detail::utf8Sequence(lead, min, max) >= std::max<std::size_t>(context.buffered, context.offset);
  }

  /*!
   * Quote the input around an error: 10 bytes before it (character in error included) and 10 after it. Characters
   * are not cut.
   *
   * \param context the reader context
   * \param position the number of quoted characters before the one in error
   *
   * \return the characters
   */
  std::string
  quoteInput(const anch::json::ReaderContext& context, std::size_t& position) {
    std::string res;
    position = 0;
    const std::size_t end = std::min(context.offset + QUOTED, context.bufferSize);
    std::size_t index = (context.offset > QUOTED) ? context.offset - QUOTED : 0;
    while(index + 1 < context.offset && (static_cast<unsigned char>(context.buffer[index]) & 0xC0) == 0x80) {
      ++index; // end of a character which begins before the quoted bytes
    }
    while(index < end && !isCut(context, index)) {
      if(context.buffer[index] == '\0') { // end of data
	if(index >= context.offset) {
	  break;
	}
	++index;
	continue;
      }
      if(index + 1 < context.offset) {
	++position;
      }
      index += appendCharacter(res, context.buffer + index);
    }
    return res;
  }

}

static std::string
computeErrorMessage(const ErrorCode& code, const anch::json::ReaderContext& context, std::string_view message) {
  std::size_t position;
  const std::string input = quoteInput(context, position);
  std::ostringstream oss;
  if(!message.empty()) {
    oss << message;
  } else {
    switch(code) {
    case ErrorCode::INVALID_FORMAT:
      if(context.offset == 0 || context.buffer[context.offset - 1] == '\0') {
	oss << "Unexpected end of data";
      } else {
	std::string character;
	appendCharacter(character, context.buffer + context.offset - 1);
	oss << "Unexpected character '" << character << "' found at " << position;
      }
      break;
    case ErrorCode::UNEXPECTED_FIELD:
      oss << "Unexpected field found";
      break;
    case ErrorCode::POTENTIAL_OVERFLOW:
      oss << "Potential overflow";
      break;
    case ErrorCode::MISSING_FIELD:
      oss << "Missing required field";
      break;
    case ErrorCode::CONSTRAINT_VIOLATION:
      oss << "Constraint violation";
      break;
    case ErrorCode::PAYLOAD_TOO_LARGE:
      oss << "Payload is larger than " << context.options.max_payload << " characters";
      break;
    default:
      oss << "Unexpected error found at " << context.offset;
    }
  }
  oss << " near '" << input << '\'';
  return oss.str();
}

// Constructors +
MappingError::MappingError(ErrorCode code, const anch::json::ReaderContext& context):
  std::exception(), _code(code), _msg(), _detail(computeErrorMessage(code, context, std::string_view())), _path() {
  computeMessage();
}

MappingError::MappingError(ErrorCode code, const anch::json::ReaderContext& context, std::string_view message):
  std::exception(), _code(code), _msg(), _detail(computeErrorMessage(code, context, message)), _path() {
  computeMessage();
}

MappingError::MappingError(ErrorCode code, std::string_view message):
  std::exception(), _code(code), _msg(), _detail(message), _path() {
  computeMessage();
}
// Constructors -

// Destructor +
MappingError::~MappingError() {
  // Nothing to do
}
// Destructor -

// Methods +
const char*
MappingError::what() const noexcept {
  return _msg.data();
}

void
MappingError::prependField(std::string_view field) {
  std::string path;
  anch::json::detail::appendField(path, field);
  prependPath(path);
}

void
MappingError::prependIndex(std::size_t index) {
  std::string path;
  anch::json::detail::appendIndex(path, index);
  prependPath(path);
}

void
MappingError::prependPath(std::string_view path) {
  _path.insert(0, path);
  computeMessage();
}

void
MappingError::computeMessage() {
  if(_path.empty()) {
    _msg = _detail;
  } else {
    _msg = _path + ": " + _detail;
  }
}
// Methods -

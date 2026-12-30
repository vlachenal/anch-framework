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
#include "yaml/detail/scalarReader.hpp"

using anch::yaml::detail::ScalarReader;
using anch::yaml::detail::Text;

Text
ScalarReader::quoted(std::ptrdiff_t indent) {
  Text text;
  text.offset = _scanner.offset();
  if(_scanner.peek() == '"') {
    doubleQuoted(text, indent);
  } else {
    singleQuoted(text, indent);
  }
  return text;
}

std::size_t
ScalarReader::nextQuotedLine(const char* position, std::ptrdiff_t indent) {
  const Line line = nextLine(position, indent);
  if(line.tab != nullptr) {
    _scanner.fail("a tabulation can not be used for the indentation", _scanner.offset(line.tab));
  }
  _scanner.move(line.text, line.begin);
  if(line.text != _scanner.end()) {
    if(line.indent - line.begin <= indent) {
      _scanner.fail("a line of a quoted scalar is not indented");
    }
    if(_scanner.marker()) {
      _scanner.fail("document marker in a quoted scalar");
    }
  }
  return line.breaks;
}

// Single quoted scalars +
void
ScalarReader::singleQuoted(Text& text, std::ptrdiff_t indent) {
  const char* const end = _scanner.end();
  const char* begin = _scanner.current() + 1; // text which is not in the buffer yet
  const char* iter = begin;
  while(true) {
    iter = find<'\'', '\n', '\r'>(iter, end);
    if(iter == end) {
      _scanner.fail("end of a single quoted scalar is missing", text.offset);
    }
    if(*iter == '\'' && (end - iter == 1 || iter[1] != '\'')) {
      break;
    }
    if(!text.copied) {
      _buffer.clear();
      text.copied = true;
    }
    if(*iter == '\'') { // quote escaped by another one
      _buffer.append(begin, iter + 1);
      iter += 2;
    } else {
      _buffer.append(begin, beforeBlanks(begin, iter));
      fold(nextQuotedLine(iter, indent));
      text.multiline = true;
      iter = _scanner.current();
    }
    begin = iter;
  }
  if(text.copied) {
    text.view = _buffer.append(begin, iter);
  } else {
    text.view = std::string_view(begin, iter);
  }
  _scanner.move(iter + 1);
}
// Single quoted scalars -

// Double quoted scalars +
void
ScalarReader::doubleQuoted(Text& text, std::ptrdiff_t indent) {
  const char* const end = _scanner.end();
  const char* begin = _scanner.current() + 1; // text which is not in the buffer yet
  const char* iter = begin;
  while(true) {
    iter = find<'"', '\\', '\n', '\r'>(iter, end);
    if(iter == end) {
      _scanner.fail("end of a double quoted scalar is missing", text.offset);
    }
    if(*iter == '"') {
      break;
    }
    if(!text.copied) {
      _buffer.clear();
      text.copied = true;
    }
    if(*iter != '\\') {
      _buffer.append(begin, beforeBlanks(begin, iter));
      fold(nextQuotedLine(iter, indent));
      text.multiline = true;
    } else if(end - iter > 1 && is(iter[1], BREAK)) { // escaped line break: it is removed, white spaces before are kept
      _buffer.append(begin, iter);
      _buffer.append(nextQuotedLine(iter + 1, indent) - 1, '\n');
      text.multiline = true;
    } else {
      _buffer.append(begin, iter);
      _scanner.move(iter);
      escape();
    }
    iter = _scanner.current();
    begin = iter;
  }
  if(text.copied) {
    text.view = _buffer.append(begin, iter);
  } else {
    text.view = std::string_view(begin, iter);
  }
  _scanner.move(iter + 1);
}

void
ScalarReader::escape() {
  const std::size_t offset = _scanner.offset();
  _scanner.advance(1);
  const char c = _scanner.peek();
  if(_scanner.finished()) {
    _scanner.fail("end of a double quoted scalar is missing", offset);
  }
  _scanner.advance(1);
  switch(c) {
  case '0':
    _buffer += '\0';
    break;
  case 'a':
    _buffer += '\a';
    break;
  case 'b':
    _buffer += '\b';
    break;
  case 't':
  case '\t':
    _buffer += '\t';
    break;
  case 'n':
    _buffer += '\n';
    break;
  case 'v':
    _buffer += '\v';
    break;
  case 'f':
    _buffer += '\f';
    break;
  case 'r':
    _buffer += '\r';
    break;
  case 'e':
    _buffer += '\x1B';
    break;
  case ' ':
  case '"':
  case '/':
  case '\\':
    _buffer += c;
    break;
  case 'N': // next line
    append(_buffer, 0x85);
    break;
  case '_': // non-breaking space
    append(_buffer, 0xA0);
    break;
  case 'L': // line separator
    append(_buffer, 0x2028);
    break;
  case 'P': // paragraph separator
    append(_buffer, 0x2029);
    break;
  case 'x':
    append(_buffer, hexadecimal(2, offset));
    break;
  case 'u':
    append(_buffer, unicode(4, offset));
    break;
  case 'U':
    append(_buffer, unicode(8, offset));
    break;
  default:
    _scanner.fail("invalid escape sequence", offset);
  }
}

uint32_t
ScalarReader::hexadecimal(std::size_t digits, std::size_t offset) {
  uint32_t value = 0;
  for(std::size_t i = 0 ; i < digits ; ++i) {
    const int digit = hexValue(_scanner.peek());
    if(digit < 0) {
      _scanner.fail("invalid escape sequence", offset);
    }
    value = (value << 4) | static_cast<uint32_t>(digit);
    _scanner.advance(1);
  }
  return value;
}

uint32_t
ScalarReader::unicode(std::size_t digits, std::size_t offset) {
  uint32_t value = hexadecimal(digits, offset);
  const bool high = digits == 4 && value >= 0xD800 && value <= 0xDBFF;
  if(high && std::string_view(_scanner.current(), _scanner.end()).starts_with("\\u")) {
    _scanner.advance(2);
    const uint32_t low = hexadecimal(4, offset);
    if(low < 0xDC00 || low > 0xDFFF) {
      _scanner.fail("invalid pair of UTF-16 surrogates", offset);
    }
    return 0x10000 + ((value - 0xD800) << 10) + (low - 0xDC00);
  }
  if(value > 0x10FFFF || (value >= 0xD800 && value <= 0xDFFF)) {
    _scanner.fail("escape sequence of an invalid character", offset);
  }
  return value;
}
// Double quoted scalars -

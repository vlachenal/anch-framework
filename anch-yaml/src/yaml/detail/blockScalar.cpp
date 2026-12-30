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

#include <algorithm>

using anch::yaml::detail::ScalarReader;
using anch::yaml::detail::Text;

Text
ScalarReader::block(std::ptrdiff_t indent) {
  Text text;
  text.offset = _scanner.offset();
  text.copied = true;
  text.multiline = true;
  _buffer.clear();
  // Header +
  const bool folded = _scanner.peek() == '>';
  _scanner.advance(1);
  char chomping = '\0';
  std::ptrdiff_t digit = 0;
  while(true) {
    const char c = _scanner.peek();
    if((c == '+' || c == '-') && chomping == '\0') {
      chomping = c;
    } else if(c >= '1' && c <= '9' && digit == 0) {
      digit = c - '0';
    } else {
      break;
    }
    _scanner.advance(1);
  }
  _scanner.checkLineEnd("the header of a block scalar");
  _scanner.skipLine();
  // Header -
  if(!_scanner.finished()) {
    const char* const lines = afterBreak(_scanner.current(), _scanner.end());
    const std::size_t breaks = blockLines(lines, (digit == 0) ? blockIndent(lines, indent)
					  : std::max<std::ptrdiff_t>(indent, 0) + digit, folded);
    // Chomping: the last line breaks are kept (+), removed (-), or one of them is kept
    if(chomping == '+') {
      _buffer.append(breaks, '\n');
    } else if(chomping == '\0' && !_buffer.empty()) {
      _buffer += '\n';
    }
  }
  text.view = _buffer;
  return text;
}

std::ptrdiff_t
ScalarReader::blockIndent(const char* position, std::ptrdiff_t indent) const {
  const char* const end = _scanner.end();
  std::ptrdiff_t blank = 0; // indentation of the most indented blank line, before the first line
  const char* longest = nullptr;
  while(true) {
    const char* const line = position;
    position = afterSpaces(line, end);
    const std::ptrdiff_t spaces = position - line;
    if(position != end && is(*position, BREAK)) {
      if(spaces > blank) {
	blank = spaces;
	longest = position;
      }
      position = afterBreak(position, end);
      continue;
    }
    if(position == end || spaces <= indent || (spaces == 0 && _scanner.marker(line))) { // no line
      return std::max({blank, spaces, indent + 1});
    }
    if(blank > spaces) {
      _scanner.fail("a blank line at the beginning of a block scalar is more indented than its first line",
		    _scanner.offset(longest));
    }
    return spaces;
  }
}

std::size_t
ScalarReader::blockLines(const char* position, std::ptrdiff_t indent, bool folded) {
  const char* const end = _scanner.end();
  bool first = true;
  bool literal = false;     // the previous line begins with a white space: the line breaks around it are not folded
  std::size_t breaks = 0;   // line breaks which are not in the buffer yet
  const char* line = position;
  while(line != end) {
    const char* const spaces = afterSpaces(line, end);
    const char* const text = (spaces - line > indent) ? line + indent : spaces;
    if(text == end) { // blank line without line break
      ++breaks;
      line = end;
      break;
    }
    if(is(*text, BREAK)) { // blank line
      ++breaks;
      line = afterBreak(text, end);
      continue;
    }
    if(text - line < indent || (indent == 0 && _scanner.marker(line))) { // end of the scalar
      if(*text == '\t') {
	_scanner.fail("a tabulation can not be used for the indentation", _scanner.offset(text));
      }
      break;
    }
    const bool blank = is(*text, BLANK);
    if(folded && !first && !literal && !blank) {
      fold(breaks);
    } else {
      _buffer.append(breaks, '\n');
    }
    const char* const stop = find<'\n', '\r'>(text, end);
    _buffer.append(text, stop);
    first = false;
    literal = blank;
    breaks = 1;
    line = (stop == end) ? end : afterBreak(stop, end);
  }
  _scanner.move(line, line);
  return breaks;
}

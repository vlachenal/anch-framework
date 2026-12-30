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
#include "yaml/detail/scanner.hpp"

#include <string>

using anch::yaml::ErrorCode;
using anch::yaml::detail::Gap;
using anch::yaml::detail::Scanner;

// Constructors +
Scanner::Scanner(std::string_view text) noexcept:
  _begin(text.data() == nullptr ? "" : text.data()), _end(_begin + text.size()), _current(_begin), _line(_begin),
  _gapEnd(nullptr), _gap() {
  // Nothing to do
}
// Constructors -

// Separations +
const Gap&
Scanner::skip() noexcept {
  if(_current == _gapEnd) {
    return _gap;
  }
  const char* iter = _current;
  const bool first = iter == _line;
  _gap = {.newline = first, .blank = first};
  while(true) {
    const char* const start = iter;
    iter = afterSpaces(iter, _end);
    if(_gap.newline) {
      _gap.indent = iter - _line;
    }
    if(iter != _end && *iter == '\t') {
      _gap.tab = true;
      iter = afterBlanks(iter, _end);
    }
    _gap.blank = _gap.blank || iter != start;
    if(iter != _end && *iter == '#' && _gap.blank) { // comment
      iter = find<'\n', '\r'>(iter, _end);
    }
    if(iter == _end || !is(*iter, BREAK)) {
      break;
    }
    iter = afterBreak(iter, _end);
    _line = iter;
    _gap = {.newline = true, .blank = true};
  }
  _current = iter;
  _gapEnd = iter;
  return _gap;
}

bool
Scanner::skipByteOrderMark() noexcept {
  if(_current != _line || !std::string_view(_current, _end).starts_with("\xEF\xBB\xBF")) {
    return false;
  }
  _current += 3;
  _line = _current;
  return true;
}

void
Scanner::checkLineEnd(std::string_view what) const {
  const char* const iter = afterBlanks(_current, _end);
  if(iter != _end && !is(*iter, BREAK) && (*iter != '#' || iter == _current)) {
    fail("unexpected content after " + std::string(what), offset(iter));
  }
}
// Separations -

// Indicators +
bool
Scanner::key() const noexcept {
  const char* const iter = afterBlanks(_current, _end);
  return iter != _end && *iter == ':' && separated(iter);
}

bool
Scanner::flowKey(bool quoted) const noexcept {
  const char* const iter = afterBlanks(_current, _end);
  return iter != _end && *iter == ':' && (quoted || separated(iter, true));
}

bool
Scanner::marker(const char* line, char c) const noexcept {
  return _end - line >= 3 && line[0] == c && line[1] == c && line[2] == c && separated(line + 2);
}
// Indicators -

// Errors +
void
Scanner::fail(std::string_view message) const {
  fail(message, offset());
}

void
Scanner::fail(std::string_view message, std::size_t offset, ErrorCode code) const {
  Position position;
  position.move(text(), offset);
  throw anch::yaml::MappingError(code, message, position.line, position.column);
}
// Errors -

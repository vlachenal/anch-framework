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

// Constructors +
ScalarReader::ScalarReader(anch::yaml::detail::Scanner& scanner): _scanner(scanner), _buffer() {
  // Nothing to do
}
// Constructors -

// Lines +
ScalarReader::Line
ScalarReader::nextLine(const char* position, std::ptrdiff_t indent) const noexcept {
  const char* const end = _scanner.end();
  Line line = {.breaks = 0, .begin = nullptr, .indent = nullptr, .text = position, .tab = nullptr};
  while(line.text != end && is(*line.text, BREAK)) {
    if(line.breaks > 0 && line.indent != line.text && line.indent - line.begin <= indent) {
      line.tab = line.indent;
    }
    ++line.breaks;
    line.begin = afterBreak(line.text, end);
    line.indent = afterSpaces(line.begin, end);
    line.text = afterBlanks(line.indent, end);
  }
  return line;
}

void
ScalarReader::fold(std::size_t breaks) {
  if(breaks == 1) {
    _buffer += ' ';
  } else {
    _buffer.append(breaks - 1, '\n');
  }
}
// Lines -

// Plain scalars +
const char*
ScalarReader::plainEnd(const char* begin, bool flow) const noexcept {
  const unsigned stops = BREAK | PLAIN_STOP | (flow ? FLOW : 0U);
  const char* const end = _scanner.end();
  const char* iter = begin;
  while(true) {
    while(iter != end && !is(*iter, stops)) {
      ++iter;
    }
    if(iter != end && *iter == ':' && !_scanner.separated(iter, flow)) {
      ++iter; // character of the scalar: http://...
    } else if(iter != end && *iter == '#' && (iter == begin || !is(iter[-1], BLANK))) {
      ++iter; // character of the scalar: page#anchor
    } else {
      break;
    }
  }
  return beforeBlanks(begin, iter);
}

Text
ScalarReader::plain(bool flow) {
  const char c = _scanner.peek();
  if(is(c, INDICATOR) || ((c == '-' || c == '?' || c == ':') && _scanner.separated(_scanner.current(), flow))) {
    _scanner.fail("unexpected " + quote(std::string_view(&c, 1)));
  }
  const char* const begin = _scanner.current();
  const char* const end = plainEnd(begin, flow);
  _scanner.move(end);
  return {.view = std::string_view(begin, end), .offset = _scanner.offset(begin), .plain = true};
}

void
ScalarReader::continuePlain(Text& text, std::ptrdiff_t indent, bool flow) {
  while(true) {
    const Line line = nextLine(afterBlanks(_scanner.current(), _scanner.end()), indent);
    if(line.breaks == 0 || line.text == _scanner.end() || line.indent - line.begin <= indent || *line.text == '#'
       || (line.text == line.begin && _scanner.marker(line.begin))
       || (*line.text == ':' && _scanner.separated(line.text, flow))
       || (flow && is(*line.text, FLOW))) {
      break; // end of the scalar
    }
    if(line.tab != nullptr) {
      _scanner.fail("a tabulation can not be used for the indentation", _scanner.offset(line.tab));
    }
    if(!text.multiline) {
      _buffer = text.view;
      text.copied = true;
      text.multiline = true;
    }
    const char* const end = plainEnd(line.text, flow);
    fold(line.breaks);
    _buffer.append(line.text, end);
    _scanner.move(end, line.begin);
  }
  if(text.multiline) {
    text.view = _buffer;
  }
}
// Plain scalars -

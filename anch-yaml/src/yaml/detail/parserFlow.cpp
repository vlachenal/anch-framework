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
#include "yaml/detail/parser.hpp"

using anch::yaml::EventType;
using anch::yaml::detail::Parser;

// Separations +
char
Parser::skipFlow() {
  const Gap& gap = _scanner.skip();
  // Innermost collection which has brackets
  const std::size_t index = _levels.size() - ((_levels.back().kind == Kind::FLOW_PAIR) ? 2 : 1);
  if(_scanner.finished()) {
    _scanner.fail("end of a flow collection is missing", _levels[index].offset);
  }
  const char c = _scanner.peek();
  if(gap.newline && gap.indent <= _levels[index].indent) {
    // The last closing bracket can have the indentation of the parent block collection: the specification refuses it,
    // but it is usual and the other readers accept it
    const bool last = (c == ']' || c == '}') && (index == 0 || !isFlow(_levels[index - 1].kind));
    if(!last || gap.indent < _levels[index].indent) {
      _scanner.fail("a line of a flow collection is not indented");
    }
  }
  if(_scanner.marker()) {
    _scanner.fail("document marker in a flow collection");
  }
  return c;
}

char
Parser::flowEntry(char close) {
  char c = skipFlow();
  if(_levels.back().state == State::NEXT) {
    if(c == ',') {
      _scanner.advance(1);
      c = skipFlow();
    } else if(c != close) {
      _scanner.fail(std::string("',' or '") + close + "' is expected in a flow collection");
    }
  }
  if(c == ',') {
    _scanner.fail("an entry is expected before ','");
  }
  _levels.back().state = State::NEXT;
  return c;
}
// Separations -

// Nodes +
void
Parser::flowNode() {
  const std::size_t offset = _scanner.offset();
  const std::ptrdiff_t indent = _levels.back().indent;
  Properties properties;
  char c = _scanner.peek();
  while(c == '&' || c == '!') {
    property(properties);
    c = skipFlow();
    if(!_scanner.gap().blank && c != ',' && c != ']' && c != '}') {
      _scanner.fail("a white space is expected after the properties of a node");
    }
  }
  if(c == ',' || c == ']' || c == '}' || _scanner.indicator(':', true)) {
    empty(properties, offset);
  } else if(c == '*') {
    alias(properties);
  } else if(c == '[' || c == '{') {
    flowCollection(indent, properties);
  } else if(c == '"' || c == '\'') {
    scalar(_scalars.quoted(indent), properties);
  } else {
    Text text = _scalars.plain(true);
    _scalars.continuePlain(text, indent, true);
    scalar(text, properties);
  }
}

EventType
Parser::flowValue() {
  if(skipFlow() != ':' || (!_levels.back().quotedKey && !_scanner.indicator(':', true))) {
    return emit(EventType::VNULL, _offset); // field without value
  }
  _scanner.advance(1);
  skipFlow();
  flowNode();
  return value();
}

EventType
Parser::flowEnd() {
  const std::size_t begin = _levels.back().offset;
  const std::size_t close = _scanner.offset();
  _scanner.advance(1);
  end(close);
  const bool last = _levels.empty() || !isFlow(_levels.back().kind);
  if(last ? _scanner.key() : (_levels.back().kind == Kind::FLOW_SEQUENCE && _scanner.flowKey(true))) {
    failCollectionKey(begin);
  }
  if(last) {
    _scanner.checkLineEnd("a flow collection");
  }
  return _event;
}
// Nodes -

// Collections +
EventType
Parser::flowSequence() {
  if(flowEntry(']') == ']') {
    return flowEnd();
  }
  const std::size_t offset = _scanner.offset();
  const bool explicitKey = _scanner.indicator('?', true);
  if(explicitKey) {
    _scanner.advance(1);
    skipFlow();
  }
  flowNode();
  if(!explicitKey) {
    const bool open = _node.type == Node::Type::FLOW_SEQUENCE || _node.type == Node::Type::FLOW_MAPPING;
    if(open || !_scanner.flowKey(_node.quoted)) {
      return value();
    }
    checkKey(offset);
  }
  // Object of one field +
  _field = name();
  begin(Kind::FLOW_PAIR, State::FIELD, offset, _levels.back().indent, Properties());
  _levels.back().quotedKey = _node.quoted;
  return _event;
  // Object of one field -
}

EventType
Parser::flowMapping() {
  if(_levels.back().state == State::VALUE) {
    _levels.back().state = State::NEXT;
    return flowValue();
  }
  if(flowEntry('}') == '}') {
    return flowEnd();
  }
  if(_scanner.indicator('?', true)) {
    _scanner.advance(1);
    skipFlow();
  }
  flowNode();
  _levels.back().state = State::VALUE;
  _levels.back().quotedKey = _node.quoted;
  return field(name());
}

EventType
Parser::flowPair() {
  Level& level = _levels.back();
  if(level.state == State::FIELD) {
    level.state = State::VALUE;
    return field(_field);
  }
  if(level.state == State::VALUE) {
    level.state = State::END;
    return flowValue();
  }
  return end(_scanner.offset());
}
// Collections -

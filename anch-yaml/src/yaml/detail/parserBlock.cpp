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

// Nodes +
void
Parser::blockNode(const Place& place) {
  const std::size_t offset = _scanner.offset();
  Start start;
  start.block = place.compact;
  if(!blockStart(place, start)) {
    empty(start.node, offset);
    return;
  }
  const char c = _scanner.peek();
  if((c == '-' || c == '?') && _scanner.indicator(c)) {
    if(!start.block || start.token.any()) {
      _scanner.fail("a block collection can not begin here");
    }
    _node.type = (c == '-') ? Node::Type::SEQUENCE : Node::Type::MAPPING;
    _node.offset = start.offset;
    _node.indent = start.column;
    _node.properties = start.node;
  } else if(c == ':' && _scanner.indicator(c)) { // empty name
    empty(start.token, _scanner.offset());
    blockField(start);
  } else if(c == '|' || c == '>') {
    merge(start.node, start.token);
    scalar(_scalars.block(place.indent), start.node);
  } else if(c == '[' || c == '{') {
    merge(start.node, start.token);
    flowCollection(place.indent, start.node);
  } else if(c == '*') {
    alias(start.token);
    if(_scanner.key()) {
      blockField(start);
    } else {
      if(start.node.any()) {
	_scanner.fail("an alias can not have properties", start.node.offset);
      }
      _scanner.checkLineEnd("an alias");
    }
  } else {
    blockScalar(place, start);
  }
}

bool
Parser::blockStart(const Place& place, Start& start) {
  while(true) {
    const Gap& gap = _scanner.skip();
    if(gap.newline) {
      // Properties which are before a line break are not the ones of the first field
      merge(start.node, start.token);
      start.token = Properties();
      start.block = !gap.tab;
    } else if(gap.tab && !start.token.any()) {
      start.block = false;
    }
    const bool inside = !gap.newline || gap.indent > place.indent
      || (place.field && gap.indent == place.indent && !gap.tab && _scanner.indicator('-'));
    if(!inside || _scanner.finished() || _scanner.marker()) {
      merge(start.node, start.token);
      return false;
    }
    if(!start.token.any()) {
      start.offset = _scanner.offset();
      start.column = _scanner.column();
    } else if(!gap.blank) {
      _scanner.fail("a white space is expected after the properties of a node");
    }
    if(_scanner.peek() != '&' && _scanner.peek() != '!') {
      return true;
    }
    property(start.token);
  }
}

void
Parser::blockScalar(const Place& place, Start& start) {
  const bool quoted = _scanner.peek() == '"' || _scanner.peek() == '\'';
  Text text = quoted ? _scalars.quoted(place.indent) : _scalars.plain(false);
  if(_scanner.key()) {
    scalar(text, start.token);
    blockField(start);
    return;
  }
  if(quoted) {
    _scanner.checkLineEnd("a quoted scalar");
  } else {
    _scalars.continuePlain(text, place.indent, false);
  }
  merge(start.node, start.token);
  scalar(text, start.node);
  if(text.multiline && _scanner.key()) {
    checkKey(start.offset);
  }
}

void
Parser::blockField(const Start& start) {
  if(!start.block) {
    _scanner.fail("a block collection can not begin here", start.offset);
  }
  checkKey(start.offset);
  _field = name();
  _scanner.skipBlanks();
  _scanner.advance(1); // ':'
  _node.type = Node::Type::FIELD;
  _node.offset = start.offset;
  _node.indent = start.column;
  _node.properties = start.node;
}
// Nodes -

// Sequences +
EventType
Parser::blockSequence() {
  const Gap& gap = _scanner.skip();
  const std::ptrdiff_t indent = _levels.back().indent;
  if(_scanner.finished() || _scanner.column() < indent || _scanner.marker()) {
    return end(_scanner.offset());
  }
  if(gap.tab) {
    _scanner.fail("a tabulation can not be used for the indentation");
  }
  if(_scanner.column() > indent) {
    _scanner.fail("an entry of an array does not have the indentation of the previous one");
  }
  if(!_scanner.indicator('-')) {
    // A sequence can have the indentation of the mapping which contains it: this is the next field of the mapping
    if(_levels.size() == 1 || isFlow(_levels[_levels.size() - 2].kind)
       || _levels[_levels.size() - 2].indent != indent) {
      _scanner.fail("'-' is expected before an entry of an array");
    }
    return end(_scanner.offset());
  }
  _scanner.advance(1);
  blockNode({.indent = indent, .compact = true, .field = false});
  return value();
}
// Sequences -

// Mappings +
EventType
Parser::blockMapping() {
  Level& level = _levels.back();
  if(level.state == State::NEXT) {
    return blockEntry();
  }
  if(level.state == State::FIELD) {
    level.state = State::VALUE;
    return field(_field);
  }
  // Value +
  level.state = State::NEXT;
  const bool compact = level.explicitKey;
  if(level.explicitKey) {
    level.explicitKey = false;
    const Gap& gap = _scanner.skip();
    if(!gap.newline || gap.tab || _scanner.column() != level.indent || !_scanner.indicator(':')) {
      return emit(EventType::VNULL, _offset); // field without value
    }
    _scanner.advance(1);
  }
  blockNode({.indent = level.indent, .compact = compact, .field = true});
  return value();
  // Value -
}

EventType
Parser::blockEntry() {
  const Gap& gap = _scanner.skip();
  Level& level = _levels.back();
  if(_scanner.finished() || _scanner.column() < level.indent || _scanner.marker()) {
    return end(_scanner.offset());
  }
  if(gap.tab) {
    _scanner.fail("a tabulation can not be used for the indentation");
  }
  if(_scanner.column() > level.indent) {
    _scanner.fail("a field does not have the indentation of the previous one");
  }
  level.state = State::VALUE;
  if(_scanner.indicator('?')) {
    level.explicitKey = true;
    _scanner.advance(1);
    blockNode({.indent = level.indent, .compact = true, .field = true});
  } else {
    blockKey();
  }
  return field(name());
}

void
Parser::blockKey() {
  const std::size_t offset = _scanner.offset();
  Properties properties;
  while(_scanner.peek() == '&' || _scanner.peek() == '!') {
    property(properties);
    if(!is(_scanner.peek(), BLANK)) {
      _scanner.fail("the name of a field is expected after its properties");
    }
    _scanner.skipBlanks();
  }
  const char c = _scanner.peek();
  if(_scanner.indicator(':')) {
    empty(properties, _scanner.offset());
  } else if(c == '*') {
    alias(properties);
  } else if(c == '[' || c == '{') {
    failCollectionKey(_scanner.offset());
  } else {
    const bool quoted = c == '"' || c == '\'';
    scalar(quoted ? _scalars.quoted(_levels.back().indent) : _scalars.plain(false), properties);
  }
  if(!_scanner.key()) {
    _scanner.fail("':' is expected after the name of a field");
  }
  checkKey(offset);
  _scanner.skipBlanks();
  _scanner.advance(1); // ':'
}
// Mappings -

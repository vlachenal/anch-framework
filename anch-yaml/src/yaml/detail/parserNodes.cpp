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

using anch::yaml::ErrorCode;
using anch::yaml::EventType;
using anch::yaml::detail::FieldNames;
using anch::yaml::detail::Parser;
using anch::yaml::detail::Value;

// Properties +
std::string_view
Parser::anchor() {
  const std::size_t offset = _scanner.offset();
  _scanner.advance(1); // '&' or '*'
  const char* const begin = _scanner.current();
  const char* iter = begin;
  while(iter != _scanner.end() && !is(*iter, BLANK | BREAK | FLOW)) {
    ++iter;
  }
  if(iter == begin) {
    _scanner.fail("name of an anchor is missing", offset);
  }
  _scanner.move(iter);
  return std::string_view(begin, iter);
}

void
Parser::property(Properties& properties) {
  if(!properties.any()) {
    properties.offset = _scanner.offset();
  }
  if(_scanner.peek() == '&') {
    if(!properties.anchor.empty()) {
      _scanner.fail("a node can not have two anchors");
    }
    properties.anchor = anchor();
  } else {
    if(properties.tag != Tag::NONE) {
      _scanner.fail("a node can not have two tags");
    }
    properties.tag = _directives.tag();
  }
}

void
Parser::merge(Properties& properties, const Properties& others) const {
  if(!others.any()) {
    return;
  }
  if(!properties.any()) {
    properties = others;
    return;
  }
  if(!others.anchor.empty()) {
    if(!properties.anchor.empty()) {
      _scanner.fail("a node can not have two anchors", others.offset);
    }
    properties.anchor = others.anchor;
  }
  if(others.tag != Tag::NONE) {
    if(properties.tag != Tag::NONE) {
      _scanner.fail("a node can not have two tags", others.offset);
    }
    properties.tag = others.tag;
  }
}
// Properties -

// Nodes +
void
Parser::scalar(const Text& text, const Properties& properties) {
  _node.type = Node::Type::SCALAR;
  _node.offset = text.offset;
  _node.quoted = !text.plain;
  _node.multiline = text.multiline;
  const Tag tag = properties.tag;
  if((tag == Tag::NONE) ? !text.plain : (tag == Tag::STR || tag == Tag::NON_SPECIFIC || tag == Tag::OTHER)) {
    _node.value.type = EventType::STRING;
    _node.value.text = text.view;
    _node.value.copied = text.copied;
  } else {
    typed(text, tag);
  }
  if(!properties.anchor.empty()) {
    if(_node.value.copied) {
      _node.value.text = _anchors.keep(_node.value.text);
      _node.value.copied = false;
    }
    _anchors.add(properties.anchor, _node.value.type, _node.value.text);
  }
}

void
Parser::typed(const Text& text, Tag tag) {
  Value& value = _node.value;
  resolve(text.view, _number, value);
  if(_options.raw_scalars) {
    value.text = text.view;
    value.copied = text.copied;
  } else {
    value.copied = value.copied || text.copied;
  }
  bool valid = true;
  switch(tag) {
  case Tag::NONE:
    break;
  case Tag::NUL:
    valid = value.type == EventType::VNULL;
    break;
  case Tag::BOOL:
    valid = value.type == EventType::TRUE || value.type == EventType::FALSE;
    break;
  case Tag::INT:
    valid = value.type == EventType::NUMBER && value.integer;
    break;
  case Tag::FLOAT:
    valid = value.type == EventType::NUMBER;
    break;
  default: // !!map, !!seq
    valid = false;
  }
  if(!valid) {
    _scanner.fail("a scalar does not match its tag", text.offset);
  }
}

void
Parser::empty(const Properties& properties, std::size_t offset) {
  scalar({.offset = properties.any() ? properties.offset : offset, .plain = true}, properties);
}

void
Parser::alias(const Properties& properties) {
  if(properties.any()) {
    _scanner.fail("an alias can not have properties", properties.offset);
  }
  _node.offset = _scanner.offset();
  _node.quoted = false;
  _node.multiline = false;
  const std::string_view name = anchor();
  const Anchors::Entry* const node = _anchors.find(name);
  if(node == nullptr) {
    _scanner.fail("anchor " + quote(name) + " is not defined", _node.offset);
  }
  if(!node->isCollection()) {
    expand(node->text(), _node.offset);
    _node.type = Node::Type::SCALAR;
    _node.value = {.type = node->type(), .text = node->text()};
    return;
  }
  if(!_anchors.isComplete(node->collection())) {
    _scanner.fail("alias " + quote(name) + " is in the node it refers to", _node.offset);
  }
  _node.type = Node::Type::ALIAS;
  _node.collection = node->collection();
}

void
Parser::flowCollection(std::ptrdiff_t indent, const Properties& properties) {
  _node.type = (_scanner.peek() == '[') ? Node::Type::FLOW_SEQUENCE : Node::Type::FLOW_MAPPING;
  _node.offset = _scanner.offset();
  _node.indent = indent;
  _node.properties = properties;
  _scanner.advance(1);
}
// Nodes -

// Fields +
FieldNames::Name
Parser::name() {
  if(_node.type != Node::Type::SCALAR) {
    failCollectionKey(_node.offset);
  }
  const Value name = _options.raw_scalars ? _node.value : fieldName(_node.value, _name);
  return {.text = name.copied ? _anchors.keep(name.text) : name.text, .offset = _node.offset};
}

void
Parser::checkKey(std::size_t offset) const {
  constexpr std::size_t MAX_SIZE = 1024;
  if(_node.multiline) {
    _scanner.fail("the name of a field must be on one line, except after '?'", offset);
  }
  const std::string_view key = _scanner.text().substr(offset, _scanner.offset() - offset);
  if(key.size() > MAX_SIZE && characters(key) > MAX_SIZE) {
    _scanner.fail("the name of a field is larger than 1024 characters, which is accepted only after '?'", offset);
  }
}

void
Parser::failCollectionKey(std::size_t offset) const {
  _scanner.fail("an object or an array can not be the name of a field", offset, ErrorCode::UNSUPPORTED);
}
// Fields -

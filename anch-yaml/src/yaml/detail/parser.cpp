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

#include <format>

using anch::yaml::ErrorCode;
using anch::yaml::EventType;
using anch::yaml::detail::Parser;
using anch::yaml::detail::Position;

// Constructors +
Parser::Parser(const anch::yaml::MappingOptions& options):
  _options(options), _scanner(std::string_view()), _directives(_scanner, _options), _scalars(_scanner), _anchors(),
  _names(), _levels(), _document(false), _node(), _number(), _name(), _field(), _expansion(0), _replayed(0),
  _event(EventType::END_DOCUMENT), _text(), _offset(0), _position() {
  // Nothing to do
}
// Constructors -

// Methods +
void
Parser::open(std::string_view text) {
  _scanner = Scanner(text);
  if(_options.max_payload != 0 && text.size() > _options.max_payload) {
    _scanner.fail(std::format("payload is larger than {} bytes", _options.max_payload), _options.max_payload,
		  ErrorCode::PAYLOAD_TOO_LARGE);
  }
  const std::size_t invalid = findInvalid(text);
  if(invalid != std::string_view::npos) {
    const unsigned char c = static_cast<unsigned char>(text[invalid]);
    _scanner.fail(c < 0x20 ? std::format("invalid character U+{:04X}", c) : "invalid UTF-8 sequence", invalid);
  }
}

EventType
Parser::next() {
  if(_anchors.isReplaying()) {
    return replay();
  }
  if(_levels.empty()) {
    return document();
  }
  switch(_levels.back().kind) {
  case Kind::BLOCK_SEQUENCE:
    return blockSequence();
  case Kind::BLOCK_MAPPING:
    return blockMapping();
  case Kind::FLOW_SEQUENCE:
    return flowSequence();
  case Kind::FLOW_MAPPING:
    return flowMapping();
  default:
    return flowPair();
  }
}

void
Parser::fail(ErrorCode code, std::string_view message) const {
  _scanner.fail(message, _offset, code);
}
// Methods -

// Accessors +
std::size_t
Parser::depth() const noexcept {
  const bool end = _event == EventType::END_OBJECT || _event == EventType::END_ARRAY;
  return _levels.size() + _replayed + (end ? 1U : 0U);
}

const Position&
Parser::position() noexcept {
  _position.move(_scanner.text(), _offset);
  return _position;
}
// Accessors -

// Documents +
EventType
Parser::document() {
  if(_document) {
    _document = false;
    return emit(EventType::END_DOCUMENT, endDocument());
  }
  if(!beginDocument()) {
    return emit(EventType::END_STREAM, _scanner.offset());
  }
  _document = true;
  blockNode({.indent = -1, .compact = false, .field = false});
  return value();
}

bool
Parser::beginDocument() {
  while(true) {
    do {
      _scanner.skip();
    } while(_scanner.skipByteOrderMark());
    bool directives = false;
    while(_scanner.column() == 0 && _scanner.peek() == '%') {
      _directives.read();
      _scanner.skip();
      directives = true;
    }
    if(_scanner.marker('-')) {
      _scanner.advance(3);
      return true;
    }
    if(directives) {
      _scanner.fail("'---' is expected after the directives");
    }
    if(_scanner.finished()) {
      return false;
    }
    if(!_scanner.marker('.')) {
      return true;
    }
    // End of document without document
    _scanner.advance(3);
    _scanner.checkLineEnd("a document marker");
  }
}

std::size_t
Parser::endDocument() {
  _scanner.skip();
  const std::size_t offset = _scanner.offset();
  if(_scanner.marker('.')) {
    _scanner.advance(3);
    _scanner.checkLineEnd("a document marker");
  } else if(!_scanner.finished() && !_scanner.marker('-')) {
    _scanner.fail("unexpected content after the end of the document");
  }
  _anchors.clear();
  _directives.clear();
  return offset;
}
// Documents -

// Events +
EventType
Parser::emit(EventType type, std::size_t offset, std::string_view text, bool copied) {
  if(_anchors.isRecording()) {
    if(copied) {
      text = _anchors.keep(text);
    }
    _anchors.record(Anchors::Entry(type, text));
  }
  _event = type;
  _text = text;
  _offset = offset;
  return type;
}

EventType
Parser::value() {
  switch(_node.type) {
  case Node::Type::SCALAR:
    return emit(_node.value.type, _node.offset, _node.value.text, _node.value.copied);
  case Node::Type::ALIAS:
    if(_anchors.isRecording()) {
      _anchors.record(Anchors::Entry(_node.collection));
    }
    _anchors.replay(_node.collection);
    _offset = _node.offset;
    return replay();
  case Node::Type::SEQUENCE:
    return begin(Kind::BLOCK_SEQUENCE, State::NEXT, _node.offset, _node.indent, _node.properties);
  case Node::Type::MAPPING:
    return begin(Kind::BLOCK_MAPPING, State::NEXT, _node.offset, _node.indent, _node.properties);
  case Node::Type::FIELD:
    return begin(Kind::BLOCK_MAPPING, State::FIELD, _node.offset, _node.indent, _node.properties);
  case Node::Type::FLOW_SEQUENCE:
    return begin(Kind::FLOW_SEQUENCE, State::FIRST, _node.offset, _node.indent, _node.properties);
  default:
    return begin(Kind::FLOW_MAPPING, State::FIRST, _node.offset, _node.indent, _node.properties);
  }
}

EventType
Parser::begin(Kind kind, State state, std::size_t offset, std::ptrdiff_t indent, const Properties& properties) {
  checkDepth(offset);
  const bool sequence = isSequence(kind);
  const Tag tag = properties.tag;
  if(tag != Tag::NONE && tag != Tag::NON_SPECIFIC && tag != Tag::OTHER && tag != (sequence ? Tag::SEQ : Tag::MAP)) {
    _scanner.fail(sequence ? "an array does not match its tag" : "an object does not match its tag",
		  properties.offset);
  }
  Level& level = _levels.emplace_back();
  level.kind = kind;
  level.state = state;
  level.indent = indent;
  level.offset = offset;
  level.names = _names.begin();
  level.anchor = properties.anchor.empty() ? NONE : _anchors.begin(properties.anchor);
  return emit(sequence ? EventType::BEGIN_ARRAY : EventType::BEGIN_OBJECT, offset);
}

EventType
Parser::end(std::size_t offset) {
  const bool sequence = isSequence(_levels.back().kind);
  const std::size_t names = _levels.back().names;
  const std::size_t anchor = _levels.back().anchor;
  _levels.pop_back();
  if(!sequence) {
    const std::optional<FieldNames::Name> duplicate = _names.end(names);
    if(duplicate) {
      failDuplicated(*duplicate);
    }
  }
  emit(sequence ? EventType::END_ARRAY : EventType::END_OBJECT, offset);
  if(anchor != NONE) {
    _anchors.end(anchor);
  }
  return _event;
}

EventType
Parser::field(const FieldNames::Name& name) {
  if(!_names.add(_levels.back().names, name.text, name.offset)) {
    failDuplicated(name);
  }
  return emit(EventType::FIELD, name.offset, name.text);
}

EventType
Parser::replay() {
  const Anchors::Entry& entry = _anchors.next();
  _event = entry.type();
  _text = entry.text();
  expand(_text, _offset);
  if(_event == EventType::BEGIN_OBJECT || _event == EventType::BEGIN_ARRAY) {
    checkDepth(_offset);
    ++_replayed;
  } else if(_event == EventType::END_OBJECT || _event == EventType::END_ARRAY) {
    --_replayed;
  }
  return _event;
}

void
Parser::checkDepth(std::size_t offset) const {
  if(_options.max_depth != 0 && _levels.size() + _replayed >= _options.max_depth) {
    _scanner.fail(std::format("depth is larger than {}", _options.max_depth), offset, ErrorCode::POTENTIAL_OVERFLOW);
  }
}

void
Parser::expand(std::string_view text, std::size_t offset) {
  _expansion += text.size() + 1;
  if(_options.max_alias_expansion != 0 && _expansion > _options.max_alias_expansion) {
    _scanner.fail(std::format("aliases give more than {} events and characters", _options.max_alias_expansion), offset,
		  ErrorCode::POTENTIAL_OVERFLOW);
  }
}

void
Parser::failDuplicated(const FieldNames::Name& name) const {
  _scanner.fail("field " + quote(name.text) + " is duplicated", name.offset, ErrorCode::DUPLICATED_FIELD);
}
// Events -

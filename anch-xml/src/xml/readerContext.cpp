/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2012 Vincent Lachenal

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
#include "xml/readerContext.hpp"

#include "xml/detail/chars.hpp"

#include <algorithm>
#include <cstring>
#include <format>

using anch::xml::Attribute;
using anch::xml::ErrorCode;
using anch::xml::EventType;
using anch::xml::QName;
using anch::xml::ReaderContext;
using anch::xml::detail::END;
using anch::xml::detail::INVALID;

// Constructors +
ReaderContext::ReaderContext(std::istream& input, const anch::xml::MappingOptions& options):
  _input(input.rdbuf()), _options(options), _buffer(std::max<std::size_t>(options.buffer_size, 64), '\0'),
  _position(0), _end(0), _payload(0), _eof(false), _peek(0), _peeked(false), _line(1), _column(0),
  _event(EventType::TEXT), _started(false), _prolog(true), _pending(), _pendingText(), _pendingTarget(), _target(),
  _done(false), _tag(false), _empty(false), _elements(), _closed(),
  _bindings(), _raw(), _attributes(), _declarations(), _name(), _text(), _depth(0) {
  // Nothing to do
}
// Constructors -

// Destructor +
ReaderContext::~ReaderContext() noexcept {
  // Nothing to do
}
// Destructor -

// Input +
std::streamsize
ReaderContext::refillBuffer(char* data, std::streamsize size) {
  return (_input == nullptr) ? 0 : _input->sgetn(data, size);
}

bool
ReaderContext::fill(std::size_t count) {
  if(_end - _position >= count) {
    return true;
  }
  if(_eof) {
    return false;
  }
  if(_position > 0) {
    std::memmove(_buffer.data(), _buffer.data() + _position, _end - _position);
    _end -= _position;
    _position = 0;
  }
  while(_end - _position < count && !_eof) {
    const std::streamsize read = refillBuffer(_buffer.data() + _end,
					      static_cast<std::streamsize>(_buffer.size() - _end));
    if(read <= 0) {
      _eof = true;
      break;
    }
    _end += static_cast<std::size_t>(read);
    _payload += static_cast<std::size_t>(read);
    if(_options.max_payload != 0 && _payload > _options.max_payload) {
      fail(ErrorCode::PAYLOAD_TOO_LARGE, "payload is larger than " + std::to_string(_options.max_payload) + " bytes");
    }
  }
  return _end - _position >= count;
}

int
ReaderContext::byte() {
  if(!fill(1)) {
    return -1;
  }
  return static_cast<unsigned char>(_buffer[_position++]);
}

char32_t
ReaderContext::decode() {
  fill(4);
  if(_position == _end) {
    return END;
  }
  char32_t c = static_cast<unsigned char>(_buffer[_position]);
  if(c < 0x80) {
    ++_position;
    if(c == '\r') { // line ends normalization
      if(_position < _end && _buffer[_position] == '\n') {
	++_position;
      }
      c = '\n';
    }
  } else {
    std::size_t index = 0;
    c = anch::xml::detail::decode(std::string_view(_buffer.data() + _position, _end - _position), index);
    if(c == INVALID) {
      ++_column;
      fail(ErrorCode::INVALID_FORMAT, "invalid UTF-8 sequence");
    }
    _position += index;
  }
  if(c == '\n') {
    ++_line;
    _column = 0;
  } else {
    ++_column;
  }
  if(!anch::xml::detail::isChar(c)) {
    fail(ErrorCode::INVALID_FORMAT, std::format("invalid character U+{:04X}", static_cast<uint32_t>(c)));
  }
  return c;
}

char32_t
ReaderContext::peek() {
  if(!_peeked) {
    _peek = decode();
    _peeked = true;
  }
  return _peek;
}

char32_t
ReaderContext::take() {
  const char32_t c = peek();
  _peeked = false;
  return c;
}

bool
ReaderContext::match(std::string_view text) {
  return fill(text.size()) && std::memcmp(_buffer.data() + _position, text.data(), text.size()) == 0;
}

bool
ReaderContext::consume(std::string_view text) {
  if(text.empty()) {
    return true;
  }
  if(_peeked) {
    if(_peek != static_cast<unsigned char>(text.front()) || !match(text.substr(1))) {
      return false;
    }
    _peeked = false;
    _position += text.size() - 1;
    _column += text.size() - 1;
    return true;
  }
  if(!match(text)) {
    return false;
  }
  _position += text.size();
  _column += text.size();
  return true;
}

void
ReaderContext::expect(std::string_view text) {
  if(!consume(text)) {
    fail(ErrorCode::INVALID_FORMAT, "'" + std::string(text) + "' expected");
  }
}

bool
ReaderContext::spaces() {
  bool found = false;
  while(anch::xml::detail::isSpace(peek())) {
    take();
    found = true;
  }
  return found;
}
// Input -

// Lexical items +
std::size_t
ReaderContext::readName(std::string& name) {
  name.clear();
  while(true) {
    const char32_t c = peek();
    if(c == END || (c != ':' && !anch::xml::detail::isNameChar(c))) {
      break;
    }
    take();
    anch::xml::detail::append(name, c);
    if(_options.max_name_size != 0 && name.size() > _options.max_name_size) {
      fail(ErrorCode::POTENTIAL_OVERFLOW, "name is larger than " + std::to_string(_options.max_name_size) + " bytes");
    }
  }
  if(name.empty()) {
    fail(ErrorCode::INVALID_FORMAT, "name expected");
  }
  if(!anch::xml::detail::isQName(name)) {
    fail(ErrorCode::INVALID_FORMAT, "invalid name '" + name + "'");
  }
  const std::size_t colon = name.find(':');
  return (colon == std::string::npos) ? 0 : colon;
}

void
ReaderContext::readReference(std::string& out) {
  if(consume("#")) {
    const bool hexadecimal = consume("x");
    char32_t value = 0;
    std::size_t digits = 0;
    while(true) {
      const char32_t c = take();
      if(c == ';') {
	break;
      }
      uint32_t digit = 0;
      if(c >= '0' && c <= '9') {
	digit = c - '0';
      } else if(hexadecimal && c >= 'a' && c <= 'f') {
	digit = c - 'a' + 10;
      } else if(hexadecimal && c >= 'A' && c <= 'F') {
	digit = c - 'A' + 10;
      } else {
	fail(ErrorCode::INVALID_FORMAT, "invalid character reference");
      }
      value = value * (hexadecimal ? 16 : 10) + digit;
      if(value > 0x10FFFF) {
	fail(ErrorCode::INVALID_FORMAT, "invalid character reference");
      }
      ++digits;
    }
    if(digits == 0 || !anch::xml::detail::isChar(value)) {
      fail(ErrorCode::INVALID_FORMAT, "invalid character reference");
    }
    anch::xml::detail::append(out, value);
    return;
  }
  std::string name;
  readName(name);
  if(!consume(";")) {
    fail(ErrorCode::INVALID_FORMAT, "';' expected after entity reference '&" + name + "'");
  }
  if(name == "lt") {
    out += '<';
  } else if(name == "gt") {
    out += '>';
  } else if(name == "amp") {
    out += '&';
  } else if(name == "apos") {
    out += '\'';
  } else if(name == "quot") {
    out += '"';
  } else {
    fail(ErrorCode::INVALID_FORMAT,
	 "undeclared entity '&" + name + ";' (document type declarations are not supported)");
  }
}

void
ReaderContext::checkText(const std::string& text) const {
  if(_options.max_text_size != 0 && text.size() > _options.max_text_size) {
    fail(ErrorCode::POTENTIAL_OVERFLOW, "text is larger than " + std::to_string(_options.max_text_size) + " bytes");
  }
}
// Lexical items -


// Methods +
EventType
ReaderContext::next() {
  if(_done && _event == EventType::END_DOCUMENT) {
    return _event;
  }
  if(_pending) {
    _text.clear();
    _text.swap(_pendingText);
    _target.swap(_pendingTarget);
    const EventType event = *_pending;
    _pending.reset();
    return markup(event);
  }
  if(!_started) {
    readStart();
  }
  if(_prolog) {
    return readProlog();
  }
  if(_empty) {
    _empty = false;
    return close();
  }
  if(_tag) {
    _tag = false;
    return consume("/") ? readEndTag() : readStartTag();
  }
  if(_done) {
    return readEpilog();
  }
  return readContent();
}

void
ReaderContext::skip() {
  if(_event != EventType::START_ELEMENT) {
    return;
  }
  const std::size_t level = _depth;
  while(next() != EventType::END_ELEMENT || _depth != level) {
    // Skip content
  }
}

void
ReaderContext::fail(ErrorCode code, const std::string& message) const {
  throw anch::xml::MappingError(code, message, _line, std::max<std::size_t>(_column, 1));
}
// Methods -

// Accessors +
EventType
ReaderContext::event() const noexcept {
  return _event;
}

const QName&
ReaderContext::name() const noexcept {
  return _name;
}

std::span<const Attribute>
ReaderContext::attributes() const noexcept {
  return _attributes;
}

std::optional<std::string_view>
ReaderContext::attribute(std::string_view local, std::string_view uri) const noexcept {
  for(const Attribute& attribute : _attributes) {
    if(attribute.name.local == local && attribute.name.uri == uri) {
      return attribute.value;
    }
  }
  return std::nullopt;
}

std::span<const anch::xml::Namespace>
ReaderContext::namespaces() const noexcept {
  return _declarations;
}

std::string_view
ReaderContext::text() const noexcept {
  return _text;
}

bool
ReaderContext::whitespace() const noexcept {
  return std::ranges::all_of(_text, [](char c) {
    return anch::xml::detail::isSpace(static_cast<unsigned char>(c));
  });
}

std::size_t
ReaderContext::depth() const noexcept {
  return _depth;
}

const anch::xml::MappingOptions&
ReaderContext::options() const noexcept {
  return _options;
}

std::size_t
ReaderContext::line() const noexcept {
  return _line;
}

std::size_t
ReaderContext::column() const noexcept {
  return _column;
}
// Accessors -

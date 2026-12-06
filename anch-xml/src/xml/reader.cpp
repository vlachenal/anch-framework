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
#include "xml/reader.hpp"

#include "chars.hpp"

#include <algorithm>
#include <cstring>
#include <format>

using anch::xml::Attribute;
using anch::xml::ErrorCode;
using anch::xml::Event;
using anch::xml::QName;
using anch::xml::Reader;
using anch::xml::detail::END;
using anch::xml::detail::INVALID;

namespace {

  /*! Namespace of the xml prefix */
  constexpr std::string_view XML_URI = "http://www.w3.org/XML/1998/namespace";

  /*! Namespace of the xmlns prefix */
  constexpr std::string_view XMLNS_URI = "http://www.w3.org/2000/xmlns/";

  /*!
   * Compare ASCII texts without case
   *
   * \param text the text
   * \param expected the expected text (lower case)
   *
   * \return \c true when they are equal
   */
  bool
  iequals(std::string_view text, std::string_view expected) {
    return std::ranges::equal(text, expected, [](char a, char b) {
      return (a >= 'A' && a <= 'Z' ? static_cast<char>(a - 'A' + 'a') : a) == b;
    });
  }

  /*!
   * Name of an element or an attribute
   *
   * \param qualified the qualified name
   * \param prefix the prefix size
   * \param uri the namespace URI
   *
   * \return the name
   */
  QName
  qname(const std::string& qualified, std::size_t prefix, std::string_view uri) {
    const std::string_view name(qualified);
    return QName{uri, name.substr(0, prefix), name.substr(prefix == 0 ? 0 : prefix + 1)};
  }

}

// Constructors +
Reader::Reader(std::istream& input, const anch::xml::MappingOptions& options):
  _input(input.rdbuf()), _options(options), _buffer(std::max<std::size_t>(options.buffer_size, 64), '\0'),
  _position(0), _end(0), _payload(0), _eof(false), _peek(0), _peeked(false), _line(1), _column(0),
  _event(Event::TEXT), _started(false), _done(false), _tag(false), _empty(false), _elements(), _closed(),
  _bindings(), _raw(), _attributes(), _name(), _text(), _depth(0) {
  // Nothing to do
}
// Constructors -

// Input +
bool
Reader::fill(std::size_t count) {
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
    const std::streamsize read = (_input == nullptr) ? 0
      : _input->sgetn(_buffer.data() + _end, static_cast<std::streamsize>(_buffer.size() - _end));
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
Reader::byte() {
  if(!fill(1)) {
    return -1;
  }
  return static_cast<unsigned char>(_buffer[_position++]);
}

char32_t
Reader::decode() {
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
Reader::peek() {
  if(!_peeked) {
    _peek = decode();
    _peeked = true;
  }
  return _peek;
}

char32_t
Reader::take() {
  const char32_t c = peek();
  _peeked = false;
  return c;
}

bool
Reader::match(std::string_view text) {
  return fill(text.size()) && std::memcmp(_buffer.data() + _position, text.data(), text.size()) == 0;
}

bool
Reader::consume(std::string_view text) {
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
Reader::expect(std::string_view text) {
  if(!consume(text)) {
    fail(ErrorCode::INVALID_FORMAT, "'" + std::string(text) + "' expected");
  }
}

bool
Reader::spaces() {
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
Reader::readName(std::string& name) {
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
Reader::readReference(std::string& out) {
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
Reader::checkText(const std::string& text) const {
  if(_options.max_text_size != 0 && text.size() > _options.max_text_size) {
    fail(ErrorCode::POTENTIAL_OVERFLOW, "text is larger than " + std::to_string(_options.max_text_size) + " bytes");
  }
}
// Lexical items -

// Markup +
void
Reader::readProlog() {
  _started = true;
  if(match("\xFE\xFF") || match("\xFF\xFE") || (fill(1) && _buffer[_position] == '\0')) {
    fail(ErrorCode::INVALID_FORMAT, "only UTF-8 documents are supported");
  }
  consume("\xEF\xBB\xBF"); // byte order mark
  if(match("<?xml") && fill(6) && anch::xml::detail::isSpace(static_cast<unsigned char>(_buffer[_position + 5]))) {
    consume("<?xml");
    readDeclaration();
  }
  while(true) {
    spaces();
    if(consume("<!--")) {
      readComment();
    } else if(consume("<!DOCTYPE")) {
      fail(ErrorCode::INVALID_FORMAT, "document type declarations (DTD) are not supported");
    } else if(consume("<?")) {
      readInstruction();
    } else if(peek() == '<') {
      return;
    } else if(peek() == END) {
      fail(ErrorCode::INVALID_FORMAT, "no root element");
    } else {
      fail(ErrorCode::INVALID_FORMAT, "unexpected character before the root element");
    }
  }
}

void
Reader::readDeclaration() {
  const auto quoted = [this]() -> std::string {
    spaces();
    expect("=");
    spaces();
    const char32_t quote = take();
    if(quote != '"' && quote != '\'') {
      fail(ErrorCode::INVALID_FORMAT, "quoted value expected");
    }
    std::string value;
    while(true) {
      const char32_t c = take();
      if(c == quote) {
	return value;
      }
      if(c == END || c == '<' || c >= 0x80 || value.size() > 64) {
	fail(ErrorCode::INVALID_FORMAT, "invalid XML declaration");
      }
      value += static_cast<char>(c);
    }
  };
  if(!spaces()) {
    fail(ErrorCode::INVALID_FORMAT, "invalid XML declaration");
  }
  expect("version");
  if(quoted() != "1.0") {
    fail(ErrorCode::INVALID_FORMAT, "only XML 1.0 documents are supported");
  }
  bool space = spaces();
  if(space && consume("encoding")) {
    const std::string encoding = quoted();
    if(!iequals(encoding, "utf-8")) {
      fail(ErrorCode::INVALID_FORMAT, "unsupported encoding '" + encoding + "': only UTF-8 documents are supported");
    }
    space = spaces();
  }
  if(space && consume("standalone")) {
    const std::string standalone = quoted();
    if(standalone != "yes" && standalone != "no") {
      fail(ErrorCode::INVALID_FORMAT, "invalid standalone declaration '" + standalone + "'");
    }
    spaces();
  }
  expect("?>");
}

void
Reader::readComment() {
  while(true) {
    const char32_t c = take();
    if(c == END) {
      fail(ErrorCode::INVALID_FORMAT, "unterminated comment");
    }
    if(c == '-' && consume("-")) {
      if(consume(">")) {
	return;
      }
      fail(ErrorCode::INVALID_FORMAT, "'--' in a comment");
    }
  }
}

void
Reader::readInstruction() {
  std::string target;
  if(readName(target) != 0 || target.find(':') != std::string::npos) {
    fail(ErrorCode::INVALID_FORMAT, "invalid processing instruction target '" + target + "'");
  }
  if(iequals(target, "xml")) {
    fail(ErrorCode::INVALID_FORMAT, "XML declaration is only allowed at the start of the document");
  }
  if(consume("?>")) {
    return;
  }
  if(!spaces()) {
    fail(ErrorCode::INVALID_FORMAT, "white space expected after processing instruction target");
  }
  while(true) {
    const char32_t c = take();
    if(c == END) {
      fail(ErrorCode::INVALID_FORMAT, "unterminated processing instruction");
    }
    if(c == '?' && consume(">")) {
      return;
    }
  }
}

void
Reader::readCData() {
  while(true) {
    const char32_t c = take();
    if(c == END) {
      fail(ErrorCode::INVALID_FORMAT, "unterminated CDATA section");
    }
    if(c == ']' && consume("]>")) {
      return;
    }
    anch::xml::detail::append(_text, c);
    checkText(_text);
  }
}

std::optional<std::string_view>
Reader::resolve(std::string_view prefix) const {
  if(prefix == "xml") {
    return XML_URI;
  }
  for(auto iter = _bindings.rbegin() ; iter != _bindings.rend() ; ++iter) {
    if(iter->prefix == prefix) {
      return std::string_view(iter->uri);
    }
  }
  if(prefix.empty()) {
    return std::string_view();
  }
  return std::nullopt;
}

Event
Reader::readStartTag() {
  if(_options.max_depth != 0 && _elements.size() >= _options.max_depth) {
    fail(ErrorCode::POTENTIAL_OVERFLOW, "depth is greater than " + std::to_string(_options.max_depth));
  }
  Element element;
  element.prefix = readName(element.qualified);
  element.bindings = 0;
  _raw.clear();
  _attributes.clear();
  bool empty = false;
  while(true) {
    const bool space = spaces();
    if(consume("/>")) {
      empty = true;
      break;
    }
    if(consume(">")) {
      break;
    }
    if(peek() == END) {
      fail(ErrorCode::INVALID_FORMAT, "unterminated start tag '<" + element.qualified + "'");
    }
    if(!space) {
      fail(ErrorCode::INVALID_FORMAT, "white space expected before attribute");
    }
    RawAttribute attribute;
    attribute.prefix = readName(attribute.qualified);
    spaces();
    expect("=");
    spaces();
    const char32_t quote = take();
    if(quote != '"' && quote != '\'') {
      fail(ErrorCode::INVALID_FORMAT, "quoted value expected for attribute '" + attribute.qualified + "'");
    }
    while(true) {
      const char32_t c = take();
      if(c == quote) {
	break;
      }
      if(c == END) {
	fail(ErrorCode::INVALID_FORMAT, "unterminated attribute value");
      }
      if(c == '<') {
	fail(ErrorCode::INVALID_FORMAT, "'<' in an attribute value");
      }
      if(c == '&') {
	readReference(attribute.value);
      } else {
	anch::xml::detail::append(attribute.value, anch::xml::detail::isSpace(c) ? U' ' : c); // normalization
      }
      checkText(attribute.value);
    }
    for(const RawAttribute& other : _raw) {
      if(other.qualified == attribute.qualified) {
	fail(ErrorCode::INVALID_FORMAT, "duplicate attribute '" + attribute.qualified + "'");
      }
    }
    if(_options.max_attributes != 0 && _raw.size() >= _options.max_attributes) {
      fail(ErrorCode::POTENTIAL_OVERFLOW, "more than " + std::to_string(_options.max_attributes) + " attributes");
    }
    _raw.push_back(std::move(attribute));
  }
  // Namespace declarations +
  for(const RawAttribute& attribute : _raw) {
    std::string prefix;
    if(attribute.qualified == "xmlns") {
      // default namespace
    } else if(attribute.prefix == 5 && attribute.qualified.starts_with("xmlns:")) {
      prefix = attribute.qualified.substr(6);
      if(attribute.value.empty()) {
	fail(ErrorCode::INVALID_FORMAT, "prefix '" + prefix + "' can not be undeclared");
      }
      if(prefix == "xmlns" || (prefix == "xml") != (attribute.value == XML_URI)) {
	fail(ErrorCode::INVALID_FORMAT, "reserved prefix or namespace '" + prefix + "'");
      }
    } else {
      continue;
    }
    if(attribute.value == XMLNS_URI || (prefix.empty() && attribute.value == XML_URI)) {
      fail(ErrorCode::INVALID_FORMAT, "reserved namespace '" + attribute.value + "'");
    }
    _bindings.push_back(Binding{std::move(prefix), attribute.value});
    ++element.bindings;
  }
  // Namespace declarations -
  // Names resolution +
  const std::string_view elementPrefix = std::string_view(element.qualified).substr(0, element.prefix);
  if(elementPrefix == "xmlns") {
    fail(ErrorCode::INVALID_FORMAT, "reserved prefix 'xmlns'");
  }
  std::optional<std::string_view> uri = resolve(elementPrefix);
  if(!uri) {
    fail(ErrorCode::INVALID_FORMAT, "unbound prefix '" + std::string(elementPrefix) + "'");
  }
  element.uri = *uri;
  for(RawAttribute& attribute : _raw) {
    if(attribute.qualified == "xmlns" || (attribute.prefix == 5 && attribute.qualified.starts_with("xmlns:"))) {
      continue;
    }
    if(attribute.prefix != 0) {
      const std::string_view prefix = std::string_view(attribute.qualified).substr(0, attribute.prefix);
      std::optional<std::string_view> attributeUri = resolve(prefix);
      if(!attributeUri) {
	fail(ErrorCode::INVALID_FORMAT, "unbound prefix '" + std::string(prefix) + "'");
      }
      attribute.uri = *attributeUri;
    }
    const Attribute view{qname(attribute.qualified, attribute.prefix, attribute.uri), attribute.value};
    for(const Attribute& other : _attributes) {
      if(other.name.uri == view.name.uri && other.name.local == view.name.local) {
	fail(ErrorCode::INVALID_FORMAT, "duplicate attribute '" + attribute.qualified + "'");
      }
    }
    _attributes.push_back(view);
  }
  // Names resolution -
  _elements.push_back(std::move(element));
  const Element& current = _elements.back();
  _name = qname(current.qualified, current.prefix, current.uri);
  _depth = _elements.size();
  _empty = empty;
  _event = Event::START_ELEMENT;
  return _event;
}

Event
Reader::readEndTag() {
  std::string name;
  readName(name);
  spaces();
  expect(">");
  if(name != _elements.back().qualified) {
    fail(ErrorCode::INVALID_FORMAT, "end tag '</" + name + ">' does not match '<" + _elements.back().qualified + ">'");
  }
  return close();
}

Event
Reader::close() {
  Element& top = _elements.back();
  for(std::size_t i = 0 ; i < top.bindings ; ++i) {
    _bindings.pop_back();
  }
  _depth = _elements.size();
  _closed = std::move(top);
  _elements.pop_back();
  _name = qname(_closed.qualified, _closed.prefix, _closed.uri);
  _attributes.clear();
  _done = _elements.empty();
  _event = Event::END_ELEMENT;
  return _event;
}

Event
Reader::readContent() {
  _text.clear();
  std::size_t brackets = 0;
  while(true) {
    const char32_t c = peek();
    if(c == END) {
      fail(ErrorCode::INVALID_FORMAT,
	   "unexpected end of document: '<" + _elements.back().qualified + ">' is not closed");
    }
    take();
    if(c == '<') {
      if(consume("!--")) {
	readComment();
      } else if(consume("![CDATA[")) {
	readCData();
      } else if(consume("?")) {
	readInstruction();
      } else if(consume("!")) {
	fail(ErrorCode::INVALID_FORMAT, "unexpected '<!' (document type declarations are not supported)");
      } else {
	break;
      }
      brackets = 0;
      continue;
    }
    if(c == '&') {
      readReference(_text);
      brackets = 0;
    } else {
      if(c == '>' && brackets >= 2) {
	fail(ErrorCode::INVALID_FORMAT, "']]>' in character data");
      }
      brackets = (c == ']') ? brackets + 1 : 0;
      anch::xml::detail::append(_text, c);
    }
    checkText(_text);
  }
  if(!_text.empty()) {
    _tag = true;
    _depth = _elements.size();
    _attributes.clear();
    _event = Event::TEXT;
    return _event;
  }
  return consume("/") ? readEndTag() : readStartTag();
}

Event
Reader::readEpilog() {
  _text.clear();
  while(true) {
    spaces();
    if(peek() == END) {
      _depth = 0;
      _event = Event::END_DOCUMENT;
      return _event;
    }
    if(consume("<!--")) {
      readComment();
    } else if(consume("<?")) {
      readInstruction();
    } else {
      fail(ErrorCode::INVALID_FORMAT, "content after the root element");
    }
  }
}
// Markup -

// Methods +
Event
Reader::next() {
  if(_done && _event == Event::END_DOCUMENT) {
    return _event;
  }
  if(!_started) {
    readProlog();
    take(); // '<'
    return readStartTag();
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
Reader::skip() {
  if(_event != Event::START_ELEMENT) {
    return;
  }
  const std::size_t level = _depth;
  while(next() != Event::END_ELEMENT || _depth != level) {
    // Skip content
  }
}

void
Reader::fail(ErrorCode code, const std::string& message) const {
  throw anch::xml::MappingError(code, message, _line, std::max<std::size_t>(_column, 1));
}
// Methods -

// Accessors +
Event
Reader::event() const noexcept {
  return _event;
}

const QName&
Reader::name() const noexcept {
  return _name;
}

std::span<const Attribute>
Reader::attributes() const noexcept {
  return _attributes;
}

std::optional<std::string_view>
Reader::attribute(std::string_view local, std::string_view uri) const noexcept {
  for(const Attribute& attribute : _attributes) {
    if(attribute.name.local == local && attribute.name.uri == uri) {
      return attribute.value;
    }
  }
  return std::nullopt;
}

std::string_view
Reader::text() const noexcept {
  return _text;
}

bool
Reader::whitespace() const noexcept {
  return std::ranges::all_of(_text, [](char c) {
    return anch::xml::detail::isSpace(static_cast<unsigned char>(c));
  });
}

std::size_t
Reader::depth() const noexcept {
  return _depth;
}

std::size_t
Reader::line() const noexcept {
  return _line;
}

std::size_t
Reader::column() const noexcept {
  return _column;
}
// Accessors -

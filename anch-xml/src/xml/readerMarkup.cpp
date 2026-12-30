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

// Markup +
void
ReaderContext::readStart() {
  _started = true;
  if(match("\xFE\xFF") || match("\xFF\xFE") || (fill(1) && _buffer[_position] == '\0')) {
    fail(ErrorCode::INVALID_FORMAT, "only UTF-8 documents are supported");
  }
  consume("\xEF\xBB\xBF"); // byte order mark
  if(match("<?xml") && fill(6) && anch::xml::detail::isSpace(static_cast<unsigned char>(_buffer[_position + 5]))) {
    consume("<?xml");
    readDeclaration();
  }
}

EventType
ReaderContext::readProlog() {
  while(true) {
    spaces();
    _text.clear();
    if(consume("<!--")) {
      readComment(_text);
      if(_options.read_comments) {
	return markup(EventType::COMMENT);
      }
    } else if(consume("<!DOCTYPE")) {
      fail(ErrorCode::INVALID_FORMAT, "document type declarations (DTD) are not supported");
    } else if(consume("<?")) {
      readInstruction(_target, _text);
      if(_options.read_comments) {
	return markup(EventType::PROCESSING_INSTRUCTION);
      }
    } else if(peek() == '<') {
      take();
      _prolog = false;
      return readStartTag();
    } else if(peek() == END) {
      fail(ErrorCode::INVALID_FORMAT, "no root element");
    } else {
      fail(ErrorCode::INVALID_FORMAT, "unexpected character before the root element");
    }
  }
}

void
ReaderContext::readDeclaration() {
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
ReaderContext::readComment(std::string& content) {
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
    if(_options.read_comments) {
      anch::xml::detail::append(content, c);
      checkText(content);
    }
  }
}

void
ReaderContext::readInstruction(std::string& target, std::string& data) {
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
    if(_options.read_comments) {
      anch::xml::detail::append(data, c);
      checkText(data);
    }
  }
}

EventType
ReaderContext::markup(EventType event) {
  _depth = _elements.size();
  _attributes.clear();
  _declarations.clear();
  _name = QName{{}, {}, (event == EventType::PROCESSING_INSTRUCTION) ? std::string_view(_target) : std::string_view()};
  _event = event;
  return _event;
}

void
ReaderContext::readCData() {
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
ReaderContext::lookupNamespace(std::string_view prefix) const noexcept {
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

EventType
ReaderContext::readStartTag() {
  if(_options.max_depth != 0 && _elements.size() >= _options.max_depth) {
    fail(ErrorCode::POTENTIAL_OVERFLOW, "depth is greater than " + std::to_string(_options.max_depth));
  }
  Element element;
  element.prefix = readName(element.qualified);
  element.bindings = 0;
  _raw.clear();
  _attributes.clear();
  _declarations.clear();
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
  std::optional<std::string_view> uri = lookupNamespace(elementPrefix);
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
      std::optional<std::string_view> attributeUri = lookupNamespace(prefix);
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
  for(std::size_t i = _bindings.size() - element.bindings ; i < _bindings.size() ; ++i) {
    _declarations.push_back(anch::xml::Namespace{_bindings[i].prefix, _bindings[i].uri});
  }
  _elements.push_back(std::move(element));
  const Element& current = _elements.back();
  _name = qname(current.qualified, current.prefix, current.uri);
  _depth = _elements.size();
  _empty = empty;
  _event = EventType::START_ELEMENT;
  return _event;
}

EventType
ReaderContext::readEndTag() {
  std::string name;
  readName(name);
  spaces();
  expect(">");
  if(name != _elements.back().qualified) {
    fail(ErrorCode::INVALID_FORMAT, "end tag '</" + name + ">' does not match '<" + _elements.back().qualified + ">'");
  }
  return close();
}

EventType
ReaderContext::close() {
  Element& top = _elements.back();
  for(std::size_t i = 0 ; i < top.bindings ; ++i) {
    _bindings.pop_back();
  }
  _depth = _elements.size();
  _closed = std::move(top);
  _elements.pop_back();
  _name = qname(_closed.qualified, _closed.prefix, _closed.uri);
  _attributes.clear();
  _declarations.clear();
  _done = _elements.empty();
  _event = EventType::END_ELEMENT;
  return _event;
}

EventType
ReaderContext::readContent() {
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
      EventType event;
      _pendingText.clear();
      if(consume("!--")) {
	readComment(_pendingText);
	event = EventType::COMMENT;
      } else if(consume("![CDATA[")) {
	readCData();
	brackets = 0;
	continue;
      } else if(consume("?")) {
	readInstruction(_pendingTarget, _pendingText);
	event = EventType::PROCESSING_INSTRUCTION;
      } else if(consume("!")) {
	fail(ErrorCode::INVALID_FORMAT, "unexpected '<!' (document type declarations are not supported)");
      } else {
	break;
      }
      brackets = 0;
      if(!_options.read_comments) {
	continue;
      }
      if(_text.empty()) {
	_text.swap(_pendingText);
	_target.swap(_pendingTarget);
	return markup(event);
      }
      _pending = event; // reported after the text
      _depth = _elements.size();
      _attributes.clear();
      _declarations.clear();
      _event = EventType::TEXT;
      return _event;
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
    _declarations.clear();
    _event = EventType::TEXT;
    return _event;
  }
  return consume("/") ? readEndTag() : readStartTag();
}

EventType
ReaderContext::readEpilog() {
  _text.clear();
  while(true) {
    spaces();
    if(peek() == END) {
      _depth = 0;
      _event = EventType::END_DOCUMENT;
      return _event;
    }
    if(consume("<!--")) {
      readComment(_text);
      if(_options.read_comments) {
	return markup(EventType::COMMENT);
      }
    } else if(consume("<?")) {
      readInstruction(_target, _text);
      if(_options.read_comments) {
	return markup(EventType::PROCESSING_INSTRUCTION);
      }
    } else {
      fail(ErrorCode::INVALID_FORMAT, "content after the root element");
    }
    _text.clear();
  }
}
// Markup -

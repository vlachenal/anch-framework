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
#include "xml/writerContext.hpp"

#include "xml/detail/chars.hpp"

#include <format>
#include <stdexcept>

using anch::xml::ErrorCode;
using anch::xml::MappingError;
using anch::xml::WriterContext;

namespace {

  /*!
   * Check a qualified name
   *
   * \param name the name
   */
  void
  checkName(std::string_view name) {
    if(!anch::xml::detail::isQName(name)) {
      throw MappingError(ErrorCode::INVALID_FORMAT, "invalid name '" + std::string(name) + "'");
    }
  }

  /*!
   * Check a text: valid UTF-8 and XML characters
   *
   * \param value the text
   */
  void
  checkText(std::string_view value) {
    std::size_t index = 0;
    while(index < value.size()) {
      const char32_t c = anch::xml::detail::decode(value, index);
      if(c == anch::xml::detail::INVALID) {
	throw MappingError(ErrorCode::INVALID_FORMAT, "invalid UTF-8 sequence");
      }
      if(!anch::xml::detail::isChar(c)) {
	throw MappingError(ErrorCode::INVALID_FORMAT, std::format("invalid character U+{:04X}", static_cast<uint32_t>(c)));
      }
    }
  }

}

// Constructors +
WriterContext::WriterContext(std::ostream& output, const anch::xml::MappingOptions& options):
  _output(output), _options(options), _elements(), _open(false), _started(false), _done(false) {
  // Nothing to do
}
// Constructors -

// Methods +
void
WriterContext::declaration() {
  if(_started) {
    throw std::logic_error("XML declaration has to be written first");
  }
  _output << R"(<?xml version="1.0" encoding="UTF-8"?>)";
  _started = true;
}

void
WriterContext::startElement(std::string_view name) {
  if(_done) {
    throw std::logic_error("only one root element can be written");
  }
  checkName(name);
  closeTag();
  if(!_elements.empty()) {
    _elements.back().children = true;
    if(!_elements.back().text) {
      indent(_elements.size());
    }
  } else if(_started) {
    indent(0);
  }
  _output << '<' << name;
  _elements.push_back(Element{std::string(name), false, false});
  _open = true;
  _started = true;
}

void
WriterContext::namespaceDeclaration(std::string_view prefix, std::string_view uri) {
  if(!prefix.empty()) {
    if(prefix.find(':') != std::string_view::npos) {
      throw MappingError(ErrorCode::INVALID_FORMAT, "invalid prefix '" + std::string(prefix) + "'");
    }
    if(uri.empty()) {
      throw MappingError(ErrorCode::INVALID_FORMAT, "prefix '" + std::string(prefix) + "' can not be undeclared");
    }
    attribute("xmlns:" + std::string(prefix), uri);
  } else {
    attribute("xmlns", uri);
  }
}

void
WriterContext::attribute(std::string_view name, std::string_view value) {
  if(!_open) {
    throw std::logic_error("attributes have to be written before the content of the element");
  }
  checkName(name);
  checkText(value);
  _output << ' ' << name << "=\"";
  escape(value, true);
  _output << '"';
}

void
WriterContext::text(std::string_view value) {
  if(_elements.empty()) {
    throw std::logic_error("text has to be written in an element");
  }
  checkText(value);
  closeTag();
  _elements.back().text = true;
  escape(value, false);
}

void
WriterContext::cdata(std::string_view value) {
  if(_elements.empty()) {
    throw std::logic_error("text has to be written in an element");
  }
  checkText(value);
  closeTag();
  _elements.back().text = true;
  _output << "<![CDATA[";
  std::size_t start = 0;
  std::size_t end = value.find("]]>");
  while(end != std::string_view::npos) {
    _output << value.substr(start, end + 2 - start) << "]]><![CDATA[";
    start = end + 2;
    end = value.find("]]>", start);
  }
  _output << value.substr(start) << "]]>";
}

void
WriterContext::comment(std::string_view value) {
  checkText(value);
  if(value.find("--") != std::string_view::npos || value.ends_with('-')) {
    throw MappingError(ErrorCode::INVALID_FORMAT, "a comment can not contain '--' nor end with '-'");
  }
  startMarkup();
  _output << "<!--" << value << "-->";
  if(_done && _options.prettify_nbs != 0) {
    _output << '\n';
  }
}

void
WriterContext::processingInstruction(std::string_view target, std::string_view data) {
  checkName(target);
  if(target.find(':') != std::string_view::npos
     || (target.size() == 3 && (target[0] | 0x20) == 'x' && (target[1] | 0x20) == 'm' && (target[2] | 0x20) == 'l')) {
    throw MappingError(ErrorCode::INVALID_FORMAT,
		       "invalid processing instruction target '" + std::string(target) + "'");
  }
  checkText(data);
  if(data.find("?>") != std::string_view::npos
     || (!data.empty() && anch::xml::detail::isSpace(static_cast<unsigned char>(data.front())))) {
    throw MappingError(ErrorCode::INVALID_FORMAT,
		       "processing instruction data can not contain '?>' nor start with a white space");
  }
  startMarkup();
  _output << "<?" << target;
  if(!data.empty()) {
    _output << ' ' << data;
  }
  _output << "?>";
  if(_done && _options.prettify_nbs != 0) {
    _output << '\n';
  }
}

void
WriterContext::endElement() {
  if(_elements.empty()) {
    throw std::logic_error("no element to end");
  }
  const Element element = std::move(_elements.back());
  _elements.pop_back();
  if(_open) {
    _output << "/>";
    _open = false;
  } else {
    if(element.children && !element.text) {
      indent(_elements.size());
    }
    _output << "</" << element.name << '>';
  }
  if(_elements.empty()) {
    _done = true;
    if(_options.prettify_nbs != 0) {
      _output << '\n';
    }
  }
}

void
WriterContext::end() {
  while(!_elements.empty()) {
    endElement();
  }
}
// Methods -

// Accessors +
std::size_t
WriterContext::depth() const noexcept {
  return _elements.size();
}
// Accessors -

// Private methods +
void
WriterContext::closeTag() {
  if(_open) {
    _output << '>';
    _open = false;
  }
}

void
WriterContext::startMarkup() {
  closeTag();
  if(!_elements.empty()) {
    _elements.back().children = true;
    if(!_elements.back().text) {
      indent(_elements.size());
    }
  } else if(_started && !_done) {
    indent(0);
  }
  _started = true;
}

void
WriterContext::indent(std::size_t level) {
  if(_options.prettify_nbs == 0) {
    return;
  }
  _output << '\n';
  for(std::size_t i = 0 ; i < level * _options.prettify_nbs ; ++i) {
    _output << ' ';
  }
}

void
WriterContext::escape(std::string_view value, bool attribute) {
  std::size_t start = 0;
  for(std::size_t i = 0 ; i < value.size() ; ++i) {
    std::string_view replacement;
    switch(value[i]) {
    case '&':
      replacement = "&amp;";
      break;
    case '<':
      replacement = "&lt;";
      break;
    case '>':
      replacement = attribute ? std::string_view() : "&gt;";
      break;
    case '"':
      replacement = attribute ? "&quot;" : std::string_view();
      break;
    case '\r':
      replacement = "&#13;";
      break;
    case '\n':
      replacement = attribute ? "&#10;" : std::string_view();
      break;
    case '\t':
      replacement = attribute ? "&#9;" : std::string_view();
      break;
    default:
      break;
    }
    if(!replacement.empty()) {
      _output << value.substr(start, i - start) << replacement;
      start = i + 1;
    }
  }
  _output << value.substr(start);
}
// Private methods -

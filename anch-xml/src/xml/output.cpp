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
#include "xml/output.hpp"

using anch::xml::detail::Output;

// Constructors +
Output::Output(std::ostream& output, const anch::xml::MappingOptions& options):
  _writer(output, options), _options(options), _bindings(), _starts() {
  // Nothing to do
}
// Constructors -

// Methods +
const anch::xml::MappingOptions&
Output::options() const noexcept {
  return _options;
}

void
Output::declaration() {
  _writer.declaration();
}

void
Output::startElement(std::string_view local, std::string_view uri) {
  _writer.startElement(local);
  _starts.push_back(_bindings.size());
  if(lookup("") != uri) {
    _writer.namespaceDeclaration("", uri);
    _bindings.push_back(Binding{std::string(), std::string(uri)});
  }
}

void
Output::attribute(std::string_view local, std::string_view uri, std::string_view value) {
  if(uri.empty()) {
    _writer.attribute(local, value);
    return;
  }
  std::string prefix;
  for(auto iter = _bindings.rbegin() ; iter != _bindings.rend() ; ++iter) {
    if(!iter->prefix.empty() && iter->uri == uri && lookup(iter->prefix) == uri) {
      prefix = iter->prefix;
      break;
    }
  }
  if(prefix.empty()) {
    for(std::size_t index = 1 ; prefix.empty() ; ++index) {
      std::string candidate = "ns" + std::to_string(index);
      if(lookup(candidate).empty()) {
	prefix = std::move(candidate);
      }
    }
    _writer.namespaceDeclaration(prefix, uri);
    _bindings.push_back(Binding{prefix, std::string(uri)});
  }
  _writer.attribute(prefix + ':' + std::string(local), value);
}

void
Output::text(std::string_view value) {
  _writer.text(value);
}

void
Output::endElement() {
  _writer.endElement();
  _bindings.resize(_starts.back());
  _starts.pop_back();
}

std::string_view
Output::lookup(std::string_view prefix) const noexcept {
  for(auto iter = _bindings.rbegin() ; iter != _bindings.rend() ; ++iter) {
    if(iter->prefix == prefix) {
      return iter->uri;
    }
  }
  return std::string_view();
}
// Methods -

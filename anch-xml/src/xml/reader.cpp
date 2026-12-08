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

using anch::xml::Attribute;
using anch::xml::EventType;
using anch::xml::MappingError;
using anch::xml::QName;
using anch::xml::Reader;
using anch::xml::XMLItem;

// XMLItem +
XMLItem::XMLItem(const anch::xml::ReaderContext& context) noexcept:
  _type(context.event()), _name(context.name()), _attributes(context.attributes()),
  _namespaces(context.namespaces()), _text(context.text()),
  _depth(context.depth()) {
  // Nothing to do
}

EventType
XMLItem::getType() const noexcept {
  return _type;
}

const QName&
XMLItem::getName() const noexcept {
  return _name;
}

std::span<const Attribute>
XMLItem::getAttributes() const noexcept {
  return _attributes;
}

std::optional<std::string_view>
XMLItem::getAttribute(std::string_view local, std::string_view uri) const noexcept {
  for(const Attribute& attribute : _attributes) {
    if(attribute.name.local == local && attribute.name.uri == uri) {
      return attribute.value;
    }
  }
  return std::nullopt;
}

std::span<const anch::xml::Namespace>
XMLItem::getNamespaces() const noexcept {
  return _namespaces;
}

std::string_view
XMLItem::getText() const noexcept {
  return _text;
}

std::size_t
XMLItem::getDepth() const noexcept {
  return _depth;
}
// XMLItem -

// Reader +
Reader::Reader(std::istream& input, const anch::xml::MappingOptions& options):
  anch::events::Observable<XMLItem>(),
  anch::events::Observable<std::streamsize>(),
  anch::events::Observable<MappingError>(),
  anch::xml::ReaderContext(input, options) {
  // Nothing to do
}

Reader::~Reader() noexcept {
  // Nothing to do
}

void
Reader::parse() noexcept {
  try {
    EventType event;
    do {
      event = next();
      anch::events::Observable<XMLItem>::notifyObservers(XMLItem(*this));
    } while(event != EventType::END_DOCUMENT);

  } catch(const MappingError& error) {
    try {
      anch::events::Observable<MappingError>::notifyObservers(error);
    } catch(...) {
      // Nothing to do
    }

  } catch(...) {
    try {
      anch::events::Observable<MappingError>::notifyObservers(MappingError(anch::xml::ErrorCode::UNKNOWN,
									   "unexpected error", line(), column()));
    } catch(...) {
      // Nothing to do
    }
  }
}

anch::events::Observable<XMLItem>&
Reader::itemObs() {
  return *this;
}

anch::events::Observable<std::streamsize>&
Reader::sizeObs() {
  return *this;
}

anch::events::Observable<MappingError>&
Reader::errorObs() {
  return *this;
}

std::streamsize
Reader::refillBuffer(char* data, std::streamsize size) {
  const std::streamsize read = anch::xml::ReaderContext::refillBuffer(data, size);
  anch::events::Observable<std::streamsize>::notifyObservers(read);
  return read;
}
// Reader -

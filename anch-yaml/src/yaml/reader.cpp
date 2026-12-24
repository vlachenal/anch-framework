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
#include "yaml/reader.hpp"

using anch::yaml::EventType;
using anch::yaml::MappingError;
using anch::yaml::MappingOptions;
using anch::yaml::Reader;
using anch::yaml::ReaderContext;
using anch::yaml::YAMLItem;

// YAMLItem +
YAMLItem::YAMLItem(const ReaderContext& context) noexcept:
  _type(context.event()), _text(context.text()), _depth(context.depth()) {
  // Nothing to do
}

EventType
YAMLItem::getType() const noexcept {
  return _type;
}

std::string_view
YAMLItem::getText() const noexcept {
  return _text;
}

std::size_t
YAMLItem::getDepth() const noexcept {
  return _depth;
}
// YAMLItem -

// Reader +
Reader::Reader(std::string_view yaml, const MappingOptions& options):
  anch::events::Observable<YAMLItem>(),
  anch::events::Observable<std::streamsize>(),
  anch::events::Observable<MappingError>(),
  ReaderContext(yaml, options) {
  // Nothing to do
}

Reader::Reader(std::istream& input, const MappingOptions& options):
  anch::events::Observable<YAMLItem>(),
  anch::events::Observable<std::streamsize>(),
  anch::events::Observable<MappingError>(),
  ReaderContext(input, options) {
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
      anch::events::Observable<YAMLItem>::notifyObservers(YAMLItem(*this));
    } while(event != EventType::END_STREAM);

  } catch(const MappingError& error) {
    try {
      anch::events::Observable<MappingError>::notifyObservers(error);
    } catch(...) {
      // Nothing to do
    }

  } catch(...) {
    try {
      anch::events::Observable<MappingError>::notifyObservers(MappingError(anch::yaml::ErrorCode::UNKNOWN,
									   "unexpected error", line(), column()));
    } catch(...) {
      // Nothing to do
    }
  }
}

anch::events::Observable<YAMLItem>&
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
  const std::streamsize read = ReaderContext::refillBuffer(data, size);
  anch::events::Observable<std::streamsize>::notifyObservers(read);
  return read;
}
// Reader -

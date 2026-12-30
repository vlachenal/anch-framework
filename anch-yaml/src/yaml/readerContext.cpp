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
#include "yaml/readerContext.hpp"

#include <algorithm>
#include <limits>

#include "yaml/detail/parser.hpp"

using anch::yaml::ErrorCode;
using anch::yaml::EventType;
using anch::yaml::MappingOptions;
using anch::yaml::ReaderContext;

// Constructors +
ReaderContext::ReaderContext(std::string_view yaml, const MappingOptions& options):
  _options(options), _input(nullptr), _buffer(), _yaml(yaml), _opened(false),
  _parser(std::make_unique<anch::yaml::detail::Parser>(_options)), _error() {
  // Nothing to do
}

ReaderContext::ReaderContext(std::istream& input, const MappingOptions& options):
  _options(options), _input(input.rdbuf()), _buffer(), _yaml(), _opened(false),
  _parser(std::make_unique<anch::yaml::detail::Parser>(_options)), _error() {
  // Nothing to do
}
// Constructors -

// Destructor +
ReaderContext::~ReaderContext() noexcept {
  // Nothing to do
}
// Destructor -

// Methods +
std::streamsize
ReaderContext::refillBuffer(char* data, std::streamsize size) {
  return _input->sgetn(data, size);
}

void
ReaderContext::load() {
  // One more byte than the limit is enough to raise the error
  const std::size_t limit = (_options.max_payload == 0) ? std::numeric_limits<std::size_t>::max()
    : std::max(_options.max_payload, _options.max_payload + 1);
  std::size_t size = 0;
  std::size_t count = std::max<std::size_t>(_options.buffer_size, 1);
  while(size < limit && _input->sgetc() != std::streambuf::traits_type::eof()) {
    count = std::min(count, limit - size);
    _buffer.resize(size + count);
    const std::streamsize read = refillBuffer(_buffer.data() + size, static_cast<std::streamsize>(count));
    if(read <= 0) {
      break;
    }
    size += static_cast<std::size_t>(read);
    count = std::max(count, size);
  }
  _buffer.resize(size);
  _yaml = _buffer;
}

EventType
ReaderContext::next() {
  if(_error) [[unlikely]] {
    std::rethrow_exception(_error);
  }
  try {
    if(!_opened) [[unlikely]] {
      _opened = true;
      if(_input != nullptr) {
	load();
      }
      _parser->open(_yaml);
    }
    return _parser->next();
  } catch(...) {
    _error = std::current_exception();
    throw;
  }
}

void
ReaderContext::skip() {
  if(event() == EventType::FIELD) {
    next();
  }
  if(event() != EventType::BEGIN_OBJECT && event() != EventType::BEGIN_ARRAY) {
    return;
  }
  const std::size_t level = depth();
  do {
    next();
  } while(depth() != level || (event() != EventType::END_OBJECT && event() != EventType::END_ARRAY));
}

void
ReaderContext::fail(ErrorCode code, std::string_view message) const {
  _parser->fail(code, message);
}
// Methods -

// Accessors +
EventType
ReaderContext::event() const noexcept {
  return _parser->event();
}

std::string_view
ReaderContext::text() const noexcept {
  return _parser->text();
}

std::size_t
ReaderContext::depth() const noexcept {
  return _parser->depth();
}

std::size_t
ReaderContext::line() const noexcept {
  return _parser->position().line;
}

std::size_t
ReaderContext::column() const noexcept {
  return _parser->position().column;
}

const MappingOptions&
ReaderContext::options() const noexcept {
  return _options;
}
// Accessors -

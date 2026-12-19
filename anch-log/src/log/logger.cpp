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
#include "log/logger.hpp"

#include "log/record.hpp"

using std::string;
using std::vector;

using anch::log::Logger;
using anch::log::Level;
using anch::log::Writer;

namespace {

  /*!
   * \brief Message stream of a thread
   */
  struct ThreadStream {
    /*! The stream (its buffer is kept between messages) */
    std::ostringstream stream;

    /*! \c true while a message is concatenated in the stream */
    bool busy = false;
  };

  /*! Message stream of the current thread */
  thread_local ThreadStream THREAD_STREAM;

}

// MessageStream +
Logger::MessageStream::MessageStream(): _stream(nullptr), _own() {
  ThreadStream& thread = THREAD_STREAM;
  if(thread.busy) { // message logged while another one is concatenated (an operator<< which logs)
    _stream = &_own.emplace();
  } else {
    thread.busy = true;
    _stream = &thread.stream;
  }
}

Logger::MessageStream::~MessageStream() noexcept {
  if(_own) {
    return;
  }
  // Empty the buffer, keep its memory +
  std::string buffer = std::move(*_stream).str();
  buffer.clear();
  _stream->str(std::move(buffer));
  // Empty the buffer, keep its memory -
  // Initial state (std::basic_ios::init) +
  _stream->clear();
  _stream->flags(std::ios_base::skipws | std::ios_base::dec);
  _stream->precision(6);
  _stream->width(0);
  _stream->fill(' ');
  // Initial state -
  THREAD_STREAM.busy = false;
}

std::ostream&
Logger::MessageStream::stream() noexcept {
  return *_stream;
}

std::string_view
Logger::MessageStream::view() const noexcept {
  return _stream->view();
}
// MessageStream -

// Logger +

Logger::Logger(const string& name,
	       const Level level,
	       const vector<Writer*>& writers):
  _name(name),
  _level(level),
  _writers() {
  for(size_t i = 0 ; i < writers.size() ; i++) {
    _writers.push_back(writers[i]);
  }
}

Logger::~Logger() {
  // Nothing to do
}

void
Logger::write(const Level& level, std::string_view message) const noexcept {
  const anch::log::Record record{_name, level, message};
  for(Writer* writer : _writers) {
    try {
      writer->write(record);
    } catch(...) {
      // A writer error must not prevent other writers to log, nor stop the application
    }
  }
}
// Logger -

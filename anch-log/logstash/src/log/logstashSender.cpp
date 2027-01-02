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
#include "log/detail/logstashSender.hpp"

#include <algorithm>
#include <array>
#include <exception>
#include <iostream>
#include <utility>

#include <poll.h>

using anch::log::detail::LogstashSender;
using anch::network::Direction;
using anch::network::Socket;
using anch::network::SocketType;
using anch::network::TlsSocket;

namespace {

  /*! Maximum duration without sending anything on an opened connection: Logstash does not read any more */
  constexpr std::chrono::seconds SEND_TIMEOUT(30);

  /*! Maximum size given to the socket at once */
  constexpr std::size_t CHUNK_SIZE = 65536;

  /*! The memory of the queue is released after a batch larger than this size */
  constexpr std::size_t KEPT_SIZE = 1048576;

}

// Constructors +
LogstashSender::LogstashSender(LogstashSettings settings):
  _settings(std::move(settings)),
  _mutex(),
  _wait(),
  _finished(),
  _pending(),
  _taken(0),
  _lost(0),
  _descriptor(-1),
  _stop(false),
  _deadline(),
  _done(false),
  _batch(),
  _offset(0),
  _socket(),
  _tls(),
  _reported(false),
  _thread() {
  _thread = std::thread(&LogstashSender::run, this);
}
// Constructors -

// Destructor +
LogstashSender::~LogstashSender() noexcept {
  stop();
}
// Destructor -

// Methods +
void
LogstashSender::push(std::string_view line) {
  {
    std::lock_guard<std::mutex> lock(_mutex);
    if(_stop) {
      return;
    }
    const std::size_t queued = _pending.size() + _taken;
    if(queued > _settings.queueSize || line.size() > _settings.queueSize - queued) {
      ++_lost;
    } else {
      _pending += line;
    }
  }
  _wait.notify_one();
}

void
LogstashSender::stop() noexcept {
  if(!_thread.joinable()) {
    return;
  }
  {
    std::unique_lock<std::mutex> lock(_mutex);
    _deadline = std::chrono::steady_clock::now() + _settings.stopTimeout;
    _stop = true;
    _wait.notify_one();
    if(!_finished.wait_until(lock, _deadline, [this]() { return _done; }) && _descriptor >= 0) {
      ::shutdown(_descriptor, SHUT_RDWR); // ends the blocking calls of the sending thread
    }
  }
  _thread.join();
}

void
LogstashSender::run() noexcept {
  std::unique_lock<std::mutex> lock(_mutex);
  bool lastAttempt = false;
  while(take(lock)) {
    if(_stop && std::chrono::steady_clock::now() >= _deadline) {
      break;
    }
    lock.unlock();
    const bool sent = send();
    lock.lock();
    if(!sent) {
      if(lastAttempt) {
	break;
      }
      _wait.wait_for(lock, _settings.retryDelay, [this]() { return _stop; });
      lastAttempt = _stop;
    }
  }
  const auto lines = std::count(_batch.begin() + static_cast<std::ptrdiff_t>(_offset), _batch.end(), '\n')
    + std::count(_pending.begin(), _pending.end(), '\n');
  const std::uint64_t lost = _lost + static_cast<std::uint64_t>(lines);
  lock.unlock();
  if(lost > 0) {
    _reported = false;
    report(std::to_string(lost) + " messages have not been sent before the end of the application");
  }
  finish();
  lock.lock();
  _done = true;
  _finished.notify_all(); // with the lock: the sender can be destroyed as soon as it is released
}

bool
LogstashSender::take(std::unique_lock<std::mutex>& lock) {
  if(_offset < _batch.size()) { // the last ones have not been sent
    return true;
  }
  _taken = 0;
  _offset = 0;
  _batch.clear();
  if(_batch.capacity() > KEPT_SIZE) {
    _batch.shrink_to_fit();
  }
  _wait.wait(lock, [this]() { return _stop || !_pending.empty() || _lost > 0; });
  if(_pending.empty() && _lost == 0) {
    return false;
  }
  _batch.swap(_pending);
  _taken = _batch.size();
  if(_lost > 0) { // they have been lost after the lines of the queue
    try {
      _settings.appendLost(_lost, _batch);
      _lost = 0;
    } catch(...) {
      // No memory: they are told with the next lines
      _batch.resize(_taken);
    }
  }
  return true;
}

bool
LogstashSender::send() noexcept {
  try {
    if(!isAlive()) {
      close();
      open();
    }
    while(_offset < _batch.size()) {
      const std::size_t size = std::min(CHUNK_SIZE, _batch.size() - _offset);
      const char* const data = _batch.data() + _offset;
      _offset += _settings.tls ? _tls.send(data, size) : _socket.send(data, size);
    }
    _reported = false;
    return true;
  } catch(const std::exception& error) {
    report(error.what());
  } catch(...) {
    report("unknown error");
  }
  close();
  // The line which has been partially sent is sent again from its beginning
  const std::size_t end = _offset == 0 ? std::string::npos : _batch.rfind('\n', _offset - 1);
  _offset = end == std::string::npos ? 0 : end + 1;
  return false;
}

void
LogstashSender::open() {
  Socket socket = Socket::connect(_settings.host, _settings.port, SocketType::TCP, _settings.timeout);
  const int descriptor = socket.getDescriptor();
  if(_settings.tls) {
    socket.setReceiveTimeout(_settings.timeout);
    socket.setSendTimeout(_settings.timeout);
    _tls = TlsSocket(_settings.tls, std::move(socket), _settings.host);
    _tls.setSendTimeout(SEND_TIMEOUT);
  } else {
    _socket = std::move(socket);
    _socket.setSendTimeout(SEND_TIMEOUT);
  }
  std::lock_guard<std::mutex> lock(_mutex);
  _descriptor = descriptor;
}

void
LogstashSender::close() noexcept {
  {
    std::lock_guard<std::mutex> lock(_mutex);
    _descriptor = -1; // before the closure: stop must not use a descriptor which has been given to another file
  }
  if(_tls.isOpen()) {
    try {
      _tls.getSocket().shutdown(Direction::BOTH); // the TLS closure must not wait for a peer which does not read
    } catch(...) {
      // Already closed
    }
  }
  _tls.close();
  _socket.close();
}

void
LogstashSender::finish() noexcept {
  // Closing at once could destroy the last lines: TCP resets a connection closed with unread data (TLS 1.3 tickets)
  try {
    std::array<char, 512> data;
    std::chrono::milliseconds remaining{0};
    const auto wait = [this, &remaining]() {
      std::lock_guard<std::mutex> lock(_mutex);
      remaining = std::chrono::duration_cast<std::chrono::milliseconds>(_deadline - std::chrono::steady_clock::now());
      return remaining.count() > 0;
    };
    if(_tls.isOpen()) {
      _tls.shutdown();
      _tls.getSocket().shutdown(Direction::TRANSMISSION);
      while(wait()) {
	_tls.setReceiveTimeout(remaining);
	if(_tls.receive(data.data(), data.size()) == 0) {
	  break;
	}
      }
    } else if(_socket.isOpen()) {
      _socket.shutdown(Direction::TRANSMISSION);
      while(wait()) {
	_socket.setReceiveTimeout(remaining);
	if(_socket.receive(data.data(), data.size()) == 0) {
	  break;
	}
      }
    }
  } catch(...) {
    // The connection is closed anyway
  }
  close();
}

bool
LogstashSender::isAlive() const noexcept {
  const int descriptor = _descriptor; // only changed by this thread
  if(descriptor < 0) {
    return false;
  }
#ifdef POLLRDHUP
  constexpr short CLOSED = POLLRDHUP | POLLERR | POLLHUP;
  pollfd state{descriptor, POLLRDHUP, 0};
#else
  constexpr short CLOSED = POLLERR | POLLHUP;
  pollfd state{descriptor, 0, 0};
#endif
  return ::poll(&state, 1, 0) <= 0 || (state.revents & CLOSED) == 0;
}

void
LogstashSender::report(std::string_view message) noexcept {
  if(_reported) {
    return;
  }
  _reported = true;
  try {
    std::cerr << "Logstash " + _settings.host + ':' + std::to_string(_settings.port) + ": " + std::string(message)
	      << '\n'
	      << std::flush;
  } catch(...) {
    // Nothing else can be done
  }
}
// Methods -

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
#include "msg/listener.hpp"

#include "msg/msgException.hpp"
#include "log/loggerFactory.hpp"

#include <algorithm>
#include <condition_variable>
#include <stdexcept>

using anch::msg::Listener;
using anch::msg::Capability;
using anch::msg::MsgException;


namespace {

  /*!
   * Listener logger
   *
   * \return the logger
   */
  const anch::log::Logger&
  logger() {
    static const anch::log::Logger& LOG = anch::log::LoggerFactory::getLogger("anch::msg::Listener");
    return LOG;
  }

  /*!
   * Wait for a delay, interrupted by a stop request
   *
   * \param stop the stop token
   * \param delay the delay
   */
  void
  sleepFor(std::stop_token stop, std::chrono::milliseconds delay) {
    std::mutex mutex;
    std::condition_variable_any cond;
    std::unique_lock<std::mutex> lock(mutex);
    cond.wait_for(lock, stop, delay, []() { return false; });
  }

}


// Constructors +
Listener::Listener(std::shared_ptr<anch::msg::Connection> connection, anch::msg::Source source,
		   std::function<void(const anch::msg::Message&)> handler, anch::msg::ListenerOptions options):
  _connection(std::move(connection)),
  _source(std::move(source)),
  _handler(std::move(handler)),
  _options(options),
  _threads(),
  _mutex() {
  if(!_connection) {
    throw std::invalid_argument("Listener needs a connection");
  }
  if(_options.threads == 0) {
    throw std::invalid_argument("Listener needs at least one thread");
  }
  if(_options.maxDeliveries == 0) {
    throw std::invalid_argument("Listener needs at least one delivery");
  }
}
// Constructors -

// Destructor +
Listener::~Listener() noexcept {
  stop();
}
// Destructor -

// Methods +
void
Listener::start() {
  std::lock_guard<std::mutex> lock(_mutex);
  if(!_threads.empty()) {
    return;
  }
  for(uint32_t i = 0 ; i < _options.threads ; ++i) {
    _threads.emplace_back([this](std::stop_token stop) { run(stop); });
  }
}

void
Listener::stop() {
  std::lock_guard<std::mutex> lock(_mutex);
  for(std::jthread& thread : _threads) {
    thread.request_stop();
  }
  // jthread destructors join threads
  _threads.clear();
}

bool
Listener::isRunning() {
  std::lock_guard<std::mutex> lock(_mutex);
  return !_threads.empty();
}

void
Listener::run(std::stop_token stop) {
  // Without acknowledgement after processing, messages are acknowledged at reception
  const anch::msg::Acknowledge mode = _connection->capabilities().has(Capability::ACKNOWLEDGE)
    ? anch::msg::Acknowledge::CLIENT : anch::msg::Acknowledge::AUTO;
  std::chrono::milliseconds retryDelay = _options.retryDelay;
  while(!stop.stop_requested()) {
    try {
      std::unique_ptr<anch::msg::Session> session = _connection->session(mode);
      std::unique_ptr<anch::msg::Receiver> receiver = session->receiver(_source);
      retryDelay = _options.retryDelay;
      while(!stop.stop_requested()) {
	std::optional<anch::msg::Delivery> delivery = receiver->receive(_options.pollTimeout);
	if(delivery) {
	  process(*delivery);
	}
      }
      receiver->close();
      session->close();
    } catch(const std::exception& error) {
      logger().error("Listener of ", anch::msg::toString(_source), ": ", error.what(), " ; retry in ",
		     retryDelay.count(), " ms");
      sleepFor(stop, retryDelay);
      retryDelay = std::min(retryDelay * 2, _options.maxRetryDelay);
    }
  }
}

void
Listener::process(anch::msg::Delivery& delivery) {
  bool invalid = false;
  bool failed = false;
  try {
    _handler(delivery.message());
  } catch(const anch::msg::InvalidBody& error) {
    logger().error("Invalid message ", std::string(delivery.message().getId()), " from ",
		   anch::msg::toString(_source), ": ", error.what());
    invalid = true;
  } catch(const std::exception& error) {
    logger().error("Message ", std::string(delivery.message().getId()), " from ", anch::msg::toString(_source),
		   " (delivery ", delivery.deliveryCount(), "): ", error.what());
    failed = true;
  } catch(...) {
    logger().error("Message ", std::string(delivery.message().getId()), " from ", anch::msg::toString(_source),
		   " (delivery ", delivery.deliveryCount(), "): unknown error");
    failed = true;
  }
  // Provider errors are raised to run(): session is created again
  if(delivery.isSettled()) {
    return;
  }
  if(invalid) {
    delivery.reject(false);
  } else if(failed) {
    const bool requeue = delivery.deliveryCount() < _options.maxDeliveries
      && _connection->capabilities().has(Capability::REQUEUE);
    delivery.reject(requeue);
  } else {
    delivery.acknowledge();
  }
}
// Methods -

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
#include "msg/events.hpp"

#include "msg/msgException.hpp"

#include "log/loggerFactory.hpp"

using anch::msg::detail::EventSender;

namespace {

  /*!
   * Logger of event publishers
   *
   * \return the logger
   */
  const anch::log::Logger&
  logger() {
    static const anch::log::Logger& LOG = anch::log::LoggerFactory::getLogger("anch::msg::EventPublisher");
    return LOG;
  }

}

EventSender::EventSender(std::shared_ptr<anch::msg::Connection> connection, anch::msg::Destination destination,
			 anch::msg::SendOptions options):
  _connection(std::move(connection)),
  _destination(std::move(destination)),
  _options(options),
  _session(),
  _mutex() {
  // Nothing to do
}

EventSender::~EventSender() noexcept {
  std::lock_guard<std::mutex> lock(_mutex);
  if(_session) {
    try {
      _session->close();
    } catch(...) {
      // Session is lost
    }
  }
}

void
EventSender::send(anch::msg::Message& message) {
  std::lock_guard<std::mutex> lock(_mutex);
  if(!_session || _session->isClosed()) {
    _session = _connection->session();
  }
  try {
    _session->send(_destination, message, _options);
  } catch(const anch::msg::MsgException& error) {
    if(error.isFatal()) {
      try {
	_session->close();
      } catch(...) {
	// Session is lost
      }
      _session.reset();
    }
    throw;
  }
}

void
EventSender::logError(std::exception_ptr error) const noexcept {
  try {
    std::rethrow_exception(error);
  } catch(const std::exception& e) {
    logger().error("Unable to send event to ", anch::msg::toString(_destination), ": ", e.what());
  } catch(...) {
    logger().error("Unable to send event to ", anch::msg::toString(_destination), ": unknown error");
  }
}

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
#include "msg/connection.hpp"

#include "msg/msgException.hpp"

using anch::msg::Connection;
using anch::msg::Capability;
using anch::msg::MsgException;


// Constructors +
Connection::Connection(const anch::msg::Capabilities& capabilities): _capabilities(capabilities), _closed(false) {
  // Nothing to do
}
// Constructors -

// Destructor +
Connection::~Connection() noexcept {
  // Nothing to do: providers close their connections
}
// Destructor -

// Methods +
std::unique_ptr<anch::msg::Session>
Connection::session(anch::msg::Acknowledge acknowledge) {
  if(_closed) {
    throw MsgException("Connection is closed", true);
  }
  if(acknowledge == anch::msg::Acknowledge::CLIENT) {
    _capabilities.require(Capability::ACKNOWLEDGE, "CLIENT acknowledgement mode");
  }
  return makeSession(acknowledge, false);
}

std::unique_ptr<anch::msg::Session>
Connection::transactedSession() {
  if(_closed) {
    throw MsgException("Connection is closed", true);
  }
  _capabilities.require(Capability::TRANSACTIONS, "Transacted session");
  return makeSession(anch::msg::Acknowledge::AUTO, true);
}

bool
Connection::valid() const noexcept {
  return !_closed && checkConnection();
}

void
Connection::close() {
  if(_closed.exchange(true)) {
    return;
  }
  doClose();
}
// Methods -

// Accessors +
const anch::msg::Capabilities&
Connection::capabilities() const noexcept {
  return _capabilities;
}
// Accessors -

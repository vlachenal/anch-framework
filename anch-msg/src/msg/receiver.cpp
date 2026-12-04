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
#include "msg/receiver.hpp"

#include "msg/msgException.hpp"
#include "msg/session.hpp"

using anch::msg::Receiver;
using anch::msg::Delivery;
using anch::msg::MsgException;


// Constructors +
Receiver::Receiver(anch::msg::Source source, anch::msg::Acknowledge acknowledge,
		   const anch::msg::Capabilities& capabilities):
  _source(std::move(source)),
  _acknowledge(acknowledge),
  _capabilities(capabilities),
  _closed(false) {
  // Nothing to do
}
// Constructors -

// Destructor +
Receiver::~Receiver() noexcept {
  // Nothing to do: providers close their receivers
}
// Destructor -

// Methods +
std::optional<Delivery>
Receiver::receive(std::chrono::milliseconds timeout) {
  if(_closed) {
    throw MsgException("Receiver of " + anch::msg::toString(_source) + " is closed");
  }
  if(timeout < std::chrono::milliseconds::zero()) {
    timeout = std::chrono::milliseconds::zero();
  }
  std::optional<Delivery> delivery = doReceive(timeout);
  if(delivery && _acknowledge != anch::msg::Acknowledge::CLIENT) {
    acknowledge(*delivery);
  }
  return delivery;
}

std::optional<Delivery>
Receiver::receiveNoWait() {
  return receive(std::chrono::milliseconds::zero());
}

void
Receiver::close() {
  if(_closed) {
    return;
  }
  _closed = true;
  doClose();
}

Delivery
Receiver::makeDelivery(anch::msg::Message message, uint32_t deliveryCount, std::any token) {
  return Delivery(this, std::move(message), deliveryCount, std::move(token));
}

const std::any&
Receiver::tokenOf(const Delivery& delivery) noexcept {
  return delivery._token;
}

void
Receiver::acknowledge(Delivery& delivery) {
  if(delivery._settled) {
    throw MsgException("Message " + std::string(delivery.message().getId()) + " is already acknowledged or rejected");
  }
  if(_closed) {
    throw MsgException("Receiver of " + anch::msg::toString(_source) + " is closed");
  }
  doAcknowledge(delivery);
  delivery._settled = true;
}

void
Receiver::reject(Delivery& delivery, bool requeue) {
  if(delivery._settled) {
    throw MsgException("Message " + std::string(delivery.message().getId()) + " is already acknowledged or rejected");
  }
  if(_closed) {
    throw MsgException("Receiver of " + anch::msg::toString(_source) + " is closed");
  }
  if(requeue) {
    _capabilities.require(anch::msg::Capability::REQUEUE, "Delivering again a rejected message");
  }
  doReject(delivery, requeue);
  delivery._settled = true;
}
// Methods -

// Accessors +
const anch::msg::Source&
Receiver::getSource() const noexcept {
  return _source;
}

bool
Receiver::isClosed() const noexcept {
  return _closed;
}
// Accessors -

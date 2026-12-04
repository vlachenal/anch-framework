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
#include "msg/delivery.hpp"

#include "msg/receiver.hpp"

using anch::msg::Delivery;


// Constructors +
Delivery::Delivery(anch::msg::Receiver* receiver, anch::msg::Message message, uint32_t deliveryCount,
		   std::any token):
  _receiver(receiver),
  _message(std::move(message)),
  _deliveryCount(deliveryCount),
  _token(std::move(token)),
  _settled(false) {
  // Nothing to do
}
// Constructors -

// Destructor +
Delivery::~Delivery() noexcept {
  // Nothing to do: the receiver delivers again the messages which are not settled when it is closed
}
// Destructor -

// Methods +
void
Delivery::acknowledge() {
  _receiver->acknowledge(*this);
}

void
Delivery::reject(bool requeue) {
  _receiver->reject(*this, requeue);
}
// Methods -

// Accessors +
const anch::msg::Message&
Delivery::message() const noexcept {
  return _message;
}

uint32_t
Delivery::deliveryCount() const noexcept {
  return _deliveryCount;
}

bool
Delivery::isSettled() const noexcept {
  return _settled;
}
// Accessors -

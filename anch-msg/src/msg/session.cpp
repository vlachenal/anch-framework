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
#include "msg/session.hpp"

#include "msg/msgException.hpp"

#include <stdexcept>

using anch::msg::Session;
using anch::msg::Capability;
using anch::msg::MsgException;


// Constructors +
Session::Session(anch::msg::Acknowledge acknowledge, bool transacted, const anch::msg::Capabilities& capabilities):
  _acknowledge(acknowledge),
  _transacted(transacted),
  _capabilities(capabilities),
  _closed(false) {
  // Nothing to do
}
// Constructors -

// Destructor +
Session::~Session() noexcept {
  // Nothing to do: providers close their sessions
}
// Destructor -

// Methods +
void
Session::send(const anch::msg::Destination& destination, anch::msg::Message& message,
	      const anch::msg::SendOptions& options) {
  checkOpen();
  if(std::holds_alternative<anch::msg::Queue>(destination)) {
    _capabilities.require(Capability::QUEUES, "Sending to a queue");
  } else {
    _capabilities.require(Capability::TOPICS, "Sending to a topic");
  }
  if(options.priority) {
    _capabilities.require(Capability::PRIORITY, "Message priority");
    if(*options.priority > 9) {
      throw std::invalid_argument("Message priority " + std::to_string(*options.priority) + " is greater than 9");
    }
  }
  if(options.timeToLive) {
    _capabilities.require(Capability::EXPIRATION, "Message time to live");
  }
  if(options.delay) {
    _capabilities.require(Capability::DELAY, "Message delivery delay");
  }
  if(!message.getProperties().empty()) {
    _capabilities.require(Capability::PROPERTIES, "Message properties");
  }
  if(message.getId() == anch::UUID()) {
    message.setId(anch::UUID::randomTime());
  }
  if(message.getTimestamp() == anch::date::DateTime()) {
    message.setTimestamp(anch::date::DateTime::now());
  }
  doSend(destination, message, options);
}

std::unique_ptr<anch::msg::Receiver>
Session::receiver(const anch::msg::Source& source) {
  checkOpen();
  if(const anch::msg::Subscription* subscription = std::get_if<anch::msg::Subscription>(&source)) {
    _capabilities.require(Capability::TOPICS, "Subscribing to a topic");
    if(subscription->shared) {
      if(subscription->name.empty()) {
	throw std::invalid_argument("Shared subscription to topic " + subscription->topic.name + " has no name");
      }
      _capabilities.require(Capability::SHARED_SUBSCRIPTIONS, "Shared subscription");
    }
    if(!subscription->name.empty()) {
      _capabilities.require(Capability::DURABLE_SUBSCRIPTIONS, "Named subscription");
    }
  } else {
    _capabilities.require(Capability::QUEUES, "Receiving from a queue");
  }
  return makeReceiver(source);
}

void
Session::unsubscribe(const anch::msg::Subscription& subscription) {
  checkOpen();
  if(subscription.name.empty()) {
    throw std::invalid_argument("Subscription to topic " + subscription.topic.name + " has no name");
  }
  _capabilities.require(Capability::DURABLE_SUBSCRIPTIONS, "Deleting a subscription");
  doUnsubscribe(subscription);
}

void
Session::commit() {
  checkOpen();
  if(!_transacted) {
    throw MsgException("Session is not transacted");
  }
  doCommit();
}

void
Session::rollback() {
  checkOpen();
  if(!_transacted) {
    throw MsgException("Session is not transacted");
  }
  doRollback();
}

void
Session::close() {
  if(_closed) {
    return;
  }
  _closed = true;
  doClose();
}

void
Session::checkOpen() const {
  if(_closed) {
    throw MsgException("Session is closed");
  }
}
// Methods -

// Accessors +
anch::msg::Acknowledge
Session::getAcknowledge() const noexcept {
  return _acknowledge;
}

bool
Session::isTransacted() const noexcept {
  return _transacted;
}

bool
Session::isClosed() const noexcept {
  return _closed;
}

const anch::msg::Capabilities&
Session::capabilities() const noexcept {
  return _capabilities;
}
// Accessors -

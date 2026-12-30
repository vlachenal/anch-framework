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

#include "msg/stomp/detail.hpp"

namespace anch::msg::stomp::detail {

  Link::Link(std::shared_ptr<const Settings> settings, const std::optional<std::string>& clientId):
    _settings(std::move(settings)), _socket(-1), _tls(), _parser(), _open(false), _receipt(0), _subscription(0),
    _buffers() {
    try {
      if(_settings->tls) {
	_tls = anch::network::TlsSocket::connect(_settings->tls, _settings->host, _settings->port);
      } else {
	_socket = anch::network::Socket::connect(_settings->host, _settings->port, anch::network::SocketType::TCP);
      }
    } catch(const std::exception& error) {
      throw MsgException("Unable to connect to STOMP broker " + _settings->host + ':' + std::to_string(_settings->port)
			 + ": " + error.what(), true);
    }
    _open = true;
    Frame connect{"CONNECT", {}, {}};
    connect.add("accept-version", "1.2").add("host", _settings->vhost).add("heart-beat", "0,0");
    if(!_settings->login.empty()) {
      connect.add("login", _settings->login).add("passcode", _settings->passcode);
    }
    if(clientId) {
      connect.add("client-id", *clientId);
    }
    write(connect);
    const auto deadline = std::chrono::steady_clock::now() + CONNECT_TIMEOUT;
    std::optional<Frame> answer = read(deadline);
    if(!answer) {
      fail("STOMP broker did not answer to CONNECT");
    }
    if(answer->command != "CONNECTED") {
      fail("Unexpected STOMP frame " + answer->command + " instead of CONNECTED");
    }
  }

  Link::~Link() noexcept {
    close();
  }

  bool
  Link::isOpen() const noexcept {
    return _open;
  }

  void
  Link::checkOpen() const {
    if(!_open) {
      throw MsgException("STOMP session is not usable anymore", true);
    }
  }

  void
  Link::close() noexcept {
    if(_open) {
      try {
	Frame disconnect{"DISCONNECT", {}, {}};
	const std::string id = nextReceipt();
	disconnect.add("receipt", id);
	write(disconnect);
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
	while(std::optional<Frame> frame = read(deadline)) {
	  if(frame->command == "RECEIPT" && frame->header("receipt-id") == id) {
	    break;
	  }
	}
      } catch(...) {
	// Connection is closed anyway
      }
    }
    _open = false;
    _tls.close();
    _socket.close();
  }

  std::string
  Link::nextSubscription() {
    return "sub-" + std::to_string(++_subscription);
  }

  Target
  Link::queue(std::string_view name, bool subscribe) {
    Target target;
    switch(_settings->broker) {
    case Broker::ARTEMIS:
      target.destination = std::string(name);
      target.headers.emplace_back(subscribe ? "subscription-type" : "destination-type", "ANYCAST");
      break;
    case Broker::RABBITMQ:
      target.destination = "/queue/" + std::string(name);
      target.headers = queueArguments(name);  // Queue is declared again when it has expired
      break;
    default:
      target.destination = "/queue/" + std::string(name);
    }
    return target;
  }

  Target
  Link::topic(std::string_view name, bool subscribe) {
    Target target;
    if(_settings->broker == Broker::ARTEMIS) {
      target.destination = std::string(name);
      target.headers.emplace_back(subscribe ? "subscription-type" : "destination-type", "MULTICAST");
    } else {
      target.destination = "/topic/" + std::string(name);
    }
    return target;
  }

  std::vector<std::pair<std::string, std::string>>
  Link::queueArguments(std::string_view name) const {
    std::vector<std::pair<std::string, std::string>> headers;
    headers.emplace_back("x-max-priority", "9");
    if(name != _settings->deadLetterQueue) {
      headers.emplace_back("x-dead-letter-exchange", "");
      headers.emplace_back("x-dead-letter-routing-key", _settings->deadLetterQueue);
    }
    if(_settings->queueExpires && name != _settings->deadLetterQueue) {
      headers.emplace_back("x-expires", std::to_string(*_settings->queueExpires));
    }
    return headers;
  }

  void
  Link::declareDeadLetterQueue() {
    if(_settings->broker != Broker::RABBITMQ || _settings->deadLetterDeclared->load()) {
      return;
    }
    Link link(_settings, std::nullopt);
    Target target = link.queue(_settings->deadLetterQueue, true);
    Frame subscribe{"SUBSCRIBE", target.headers, {}};
    subscribe.add("destination", target.destination).add("id", "declare").add("ack", "client-individual")
      .add("prefetch-count", "1");
    link.request(subscribe);
    link.close();
    _settings->deadLetterDeclared->store(true);
  }

  void
  Link::write(const Frame& frame) {
    checkOpen();
    const std::string data = frame.encode();
    try {
      if(_settings->tls) {
	_tls.sendAll(data.data(), data.size());
      } else {
	_socket.sendAll(data.data(), data.size());
      }
    } catch(const std::exception& error) {
      fail(std::string("Unable to send STOMP frame: ") + error.what());
    }
  }

  void
  Link::request(Frame& frame) {
    const std::string id = nextReceipt();
    frame.set("receipt", id);
    write(frame);
    const auto deadline = std::chrono::steady_clock::now() + RECEIPT_TIMEOUT;
    while(true) {
      std::optional<Frame> answer = read(deadline);
      if(!answer) {
	fail("STOMP broker did not send the receipt of " + frame.command);
      }
      if(answer->command == "RECEIPT" && answer->header("receipt-id") == id) {
	return;
      }
      buffer(std::move(*answer));
    }
  }

  std::optional<Frame>
  Link::receive(const std::string& subscription, std::chrono::milliseconds timeout) {
    checkOpen();
    auto own = _buffers.find(subscription);
    if(own != _buffers.end() && !own->second.empty()) {
      Frame frame = std::move(own->second.front());
      own->second.pop_front();
      return frame;
    }
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while(std::optional<Frame> frame = read(deadline)) {
      if(frame->command == "MESSAGE" && frame->header("subscription") == subscription) {
	return frame;
      }
      buffer(std::move(*frame));
    }
    return std::nullopt;
  }

  void
  Link::requeue(const std::string& subscription, Frame frame) {
    _buffers[subscription].push_back(std::move(frame));
  }

  void
  Link::listen(const std::string& subscription) {
    _buffers[subscription];
  }

  void
  Link::forget(const std::string& subscription) {
    _buffers.erase(subscription);
  }

  std::string
  Link::nextReceipt() {
    return "receipt-" + std::to_string(++_receipt);
  }

  void
  Link::buffer(Frame&& frame) {
    if(frame.command != "MESSAGE") {
      return;  // Late receipts
    }
    std::optional<std::string_view> subscription = frame.header("subscription");
    if(!subscription) {
      return;
    }
    auto iter = _buffers.find(*subscription);
    if(iter != _buffers.end()) {
      iter->second.push_back(std::move(frame));
    }
    // Messages of closed subscriptions are not acknowledged: the broker delivers them again
  }

  void
  Link::fail(const std::string& message) {
    _open = false;
    _tls.close();
    _socket.close();
    throw MsgException(message, true);
  }

  std::optional<Frame>
  Link::read(std::chrono::steady_clock::time_point deadline) {
    std::array<char, 8192> data;
    while(true) {
      std::optional<Frame> frame;
      try {
	frame = _parser.next();
      } catch(const std::invalid_argument& error) {
	fail(std::string("Invalid STOMP frame: ") + error.what());
      }
      if(frame) {
	if(frame->command == "ERROR") {
	  std::string message = "STOMP broker error: " + std::string(frame->header("message").value_or(""));
	  if(!frame->body.empty()) {
	    message += " (" + frame->body.substr(0, 512) + ')';
	  }
	  fail(message);
	}
	return frame;
      }
      const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline
										   - std::chrono::steady_clock::now());
      if(remaining.count() <= 0) {
	return std::nullopt;
      }
      try {
	const auto timeout = std::max(remaining, std::chrono::milliseconds(1));
	std::size_t size = 0;
	if(_settings->tls) {
	  _tls.setReceiveTimeout(timeout);
	  size = _tls.receive(data.data(), data.size());
	} else {
	  _socket.setReceiveTimeout(timeout);
	  size = _socket.receive(data.data(), data.size());
	}
	if(size == 0) {
	  fail("STOMP broker closed the connection");
	}
	_parser.feed(std::string_view(data.data(), size));
      } catch(const anch::network::IOException& error) {
	if(error.code() != std::errc::resource_unavailable_try_again
	   && error.code() != std::errc::operation_would_block) {
	  fail(std::string("Unable to receive STOMP frame: ") + error.what());
	}
      }
    }
  }

}

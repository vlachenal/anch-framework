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

  /*!
   * Delivery token
   */
  struct Token {
    /*! ack header of the message */
    std::string ack;
    /*! Delivery count */
    uint32_t deliveries;
    /*! Message frame (delivered again by reject with new delivery) */
    std::shared_ptr<Frame> frame;
  };

  uint32_t
  count(int64_t value) {
    if(value < 0) {
      return 0;
    }
    return value > UINT32_MAX - 2 ? UINT32_MAX - 2 : static_cast<uint32_t>(value);
  }

  /*!
   * Integer header
   *
   * \param frame the frame
   * \param name the header name
   *
   * \return the value, if it is an integer
   */
  std::optional<int64_t>
  integerHeader(const Frame& frame, std::string_view name) {
    std::optional<std::string_view> value = frame.header(name);
    if(!value) {
      return std::nullopt;
    }
    int64_t res = 0;
    const auto [ptr, error] = std::from_chars(value->data(), value->data() + value->size(), res);
    if(error != std::errc() || ptr != value->data() + value->size()) {
      return std::nullopt;
    }
    return res;
  }

  /*!
   * Decode a MESSAGE frame
   *
   * \param frame the frame
   * \param deliveries the delivery count (output)
   *
   * \return the message
   */
  anch::msg::Message
  decode(const Frame& frame, uint32_t& deliveries) {
    std::optional<anch::codec::MediaType> contentType;
    if(std::optional<std::string_view> type = frame.header("content-type")) {
      contentType = anch::codec::MediaType::parse(*type);
    }
    anch::msg::Message message(frame.body, contentType.value_or(anch::codec::MediaType("application", "octet-stream")));
    if(std::optional<std::string_view> id = frame.header("amqp-message-id")) {
      try {
	message.setId(anch::UUID(std::string(*id)));
      } catch(const std::invalid_argument&) {
	// Not sent by AnCH: identifier is not a UUID
      }
    }
    if(std::optional<int64_t> nanos = integerHeader(frame, TIMESTAMP_HEADER)) {
      message.setTimestamp(anch::date::DateTime(std::chrono::system_clock::time_point(
	std::chrono::duration_cast<std::chrono::system_clock::duration>(std::chrono::nanoseconds(*nanos)))));
    }
    if(std::optional<std::string_view> correlation = frame.header("correlation-id")) {
      message.setCorrelationId(std::string(*correlation));
    }
    if(std::optional<std::string_view> replyTo = frame.header(REPLY_TO_HEADER)) {
      if(replyTo->starts_with("topic:")) {
	message.setReplyTo(anch::msg::Topic{std::string(replyTo->substr(6))});
      } else {
	message.setReplyTo(anch::msg::Queue{std::string(replyTo->starts_with("queue:") ? replyTo->substr(6) : *replyTo)});
      }
    } else if(std::optional<std::string_view> stomp = frame.header("reply-to")) {
      // Other clients: STOMP destination
      if(stomp->starts_with("/topic/")) {
	message.setReplyTo(anch::msg::Topic{std::string(stomp->substr(7))});
      } else {
	message.setReplyTo(anch::msg::Queue{std::string(stomp->starts_with("/queue/") ? stomp->substr(7) : *stomp)});
      }
    }
    if(std::optional<std::string_view> group = frame.header(GROUP_KEY_HEADER)) {
      message.setGroupKey(std::string(*group));
    }
    std::set<std::string_view> seen;
    for(const auto& [name, value] : frame.headers) {
      if(!reserved(name) && seen.insert(name).second) {
	message.setProperty(name, value);
      }
    }
    const uint32_t previous = count(integerHeader(frame, DELIVERIES_HEADER).value_or(0));
    deliveries = previous + 1 + (frame.header("redelivered") == "true" ? 1 : 0);
    if(std::optional<int64_t> deliveryCount = integerHeader(frame, "x-delivery-count")) {
      deliveries = std::max(deliveries, previous + 1 + count(*deliveryCount));
    }
    return message;
  }

  StompReceiver::StompReceiver(std::shared_ptr<const Settings> settings, std::shared_ptr<Link> link, bool own,
			       std::shared_ptr<const std::string> transaction, Frame subscribe, const anch::msg::Source& source,
			       anch::msg::Acknowledge acknowledge):
    anch::msg::Receiver(source, acknowledge, anch::msg::stomp::capabilities(settings->broker)),
    _settings(std::move(settings)),
    _link(std::move(link)),
    _transaction(std::move(transaction)),
    _id(),
    _own(own) {
    _id = _link->nextSubscription();
    subscribe.add("id", _id).add("ack", "client-individual");
    if(_settings->broker == Broker::RABBITMQ) {
      subscribe.add("prefetch-count", std::to_string(_settings->prefetch));
    } else if(_settings->broker == Broker::ACTIVEMQ) {
      subscribe.add("activemq.prefetchSize", std::to_string(_settings->prefetch));
    }
    _link->listen(_id);
    try {
      _link->request(subscribe);
    } catch(...) {
      _link->forget(_id);
      throw;
    }
  }

  StompReceiver::~StompReceiver() noexcept {
    try {
      close();
    } catch(...) {
      // Connection lost: the broker delivers the messages again
    }
  }

  std::optional<anch::msg::Delivery>
  StompReceiver::doReceive(std::chrono::milliseconds timeout) {
    std::optional<Frame> frame = _link->receive(_id, timeout);
    if(!frame) {
      return std::nullopt;
    }
    uint32_t deliveries = 0;
    anch::msg::Message message = decode(*frame, deliveries);
    std::string ack(frame->header("ack").value_or(frame->header("message-id").value_or("")));
    return makeDelivery(std::move(message), deliveries,
			Token{std::move(ack), deliveries, std::make_shared<Frame>(std::move(*frame))});
  }

  void
  StompReceiver::doAcknowledge(const anch::msg::Delivery& delivery) {
    const Token& token = std::any_cast<const Token&>(tokenOf(delivery));
    Frame ack{"ACK", {}, {}};
    ack.add("id", token.ack);
    transacted(ack);
    _link->write(ack);
  }

  void
  StompReceiver::doReject(const anch::msg::Delivery& delivery, bool requeue) {
    const Token& token = std::any_cast<const Token&>(tokenOf(delivery));
    if(requeue) {
      // Still unacknowledged on the broker: delivered again by this receiver with its delivery count
      Frame frame = *token.frame;
      frame.set(DELIVERIES_HEADER, std::to_string(token.deliveries));
      frame.set("redelivered", "false");
      _link->requeue(_id, std::move(frame));
      return;
    }
    if(_settings->broker == Broker::RABBITMQ || _settings->broker == Broker::ACTIVEMQ) {
      // RabbitMQ: dead letter exchange of the queue ; ActiveMQ: ActiveMQ.DLQ
      Frame nack{"NACK", {}, {}};
      nack.add("id", token.ack);
      if(_settings->broker == Broker::RABBITMQ) {
	nack.add("requeue", "false");
      }
      transacted(nack);
      _link->write(nack);
      return;
    }
    // Artemis drops NACK messages: sent to the dead letter queue, then acknowledged
    Frame send = sendFrame(*_settings, _link->queue(_settings->deadLetterQueue, false), delivery.message(), {});
    transacted(send);
    if(_settings->receipts && !send.header("transaction")) {
      _link->request(send);
    } else {
      _link->write(send);
    }
    doAcknowledge(delivery);
  }

  void
  StompReceiver::doClose() {
    _link->forget(_id);
    if(!_link->isOpen()) {
      return;
    }
    // Messages which are not acknowledged are delivered again by ActiveMQ and Artemis on UNSUBSCRIBE, by RabbitMQ
    // when the connection is closed (receivers have their own connection, except in transacted sessions)
    Frame unsubscribe{"UNSUBSCRIBE", {}, {}};
    unsubscribe.add("id", _id);
    _link->request(unsubscribe);
    if(_own) {
      _link->close();
    }
  }

  void
  StompReceiver::transacted(Frame& frame) const {
    if(!_own && _transaction && !_transaction->empty()) {
      frame.add("transaction", *_transaction);
    }
  }

}

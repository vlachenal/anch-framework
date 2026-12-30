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

#include "msg/kafka/detail.hpp"

namespace anch::msg::kafka::detail {

#ifdef ANCH_MSG_KAFKA_SHARE

  ShareReceiver::ShareReceiver(std::shared_ptr<Core> core, const anch::msg::Queue& queue,
			       anch::msg::Acknowledge acknowledge):
    anch::msg::Receiver(queue, acknowledge, anch::msg::kafka::capabilities(core->settings.queues)),
    _core(std::move(core)), _topic(queue.name), _consumer(NULL), _batch(NULL), _next(0), _pending() {
    const std::string group = _core->group("queue." + queue.name);
    _core->ensureTopic(_topic);
    _core->shareFromBeginning(group);
    rd_kafka_conf_t* conf = makeConf(_core->settings, {
	{"group.id", group},
	{"share.acknowledgement.mode", "explicit"}
      });
    char error[512];
    _consumer = rd_kafka_share_consumer_new(conf, error, sizeof(error));
    if(_consumer == NULL) {
      rd_kafka_conf_destroy(conf);
      throw MsgException("Unable to create Kafka share consumer of queue " + queue.name + ": " + error);
    }
    PartitionList topics;
    topics.add(_topic, RD_KAFKA_PARTITION_UA, RD_KAFKA_OFFSET_INVALID);
    const rd_kafka_resp_err_t res = rd_kafka_share_subscribe(_consumer, topics.list);
    if(res != RD_KAFKA_RESP_ERR_NO_ERROR) {
      rd_kafka_share_destroy(_consumer);
      throw MsgException("Unable to subscribe to Kafka topic " + _topic + ": " + describe(res));
    }
  }

  ShareReceiver::~ShareReceiver() noexcept {
    close();
  }

  std::optional<anch::msg::Delivery>
  ShareReceiver::doReceive(std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while(true) {
      while(_batch != NULL && _next < rd_kafka_messages_count(_batch)) {
	rd_kafka_message_t* record = rd_kafka_messages_get(_batch, _next++);
	if(record->err != RD_KAFKA_RESP_ERR_NO_ERROR) {
	  // Acknowledged by librdkafka according to the error
	  logger().warn("Kafka share consumer of ", _topic, ": ", rd_kafka_message_errstr(record));
	  continue;
	}
	Record received = decode(record);
	if(received.expired) {
	  acknowledge(record->partition, record->offset, RD_KAFKA_SHARE_ACKNOWLEDGE_TYPE_ACCEPT);
	  continue;
	}
	_pending.emplace(record->partition, record->offset);
	const int16_t count = rd_kafka_message_delivery_count(record);
	return makeDelivery(std::move(received.message), count < 1 ? 1U : static_cast<uint32_t>(count),
			    ShareToken{record->partition, record->offset});
      }
      if(!_pending.empty()) {
	throw MsgException("Kafka share consumer of " + _topic
			   + ": previous messages have to be acknowledged or rejected before receiving new ones");
      }
      if(_batch != NULL) {
	rd_kafka_messages_destroy(_batch);
	_batch = NULL;
	_next = 0;
      }
      const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
	deadline - std::chrono::steady_clock::now());
      if(remaining.count() < 0) {
	return std::nullopt;
      }
      rd_kafka_error_t* error = rd_kafka_share_poll(_consumer, static_cast<int>(remaining.count()), &_batch);
      if(error != NULL) {
	const std::string description = rd_kafka_error_string(error);
	const bool fatal = rd_kafka_error_is_fatal(error);
	rd_kafka_error_destroy(error);
	if(fatal) {
	  throw MsgException("Kafka share consumer of " + _topic + ": " + description, true);
	}
	logger().warn("Kafka share consumer of ", _topic, ": ", description);
      }
      if(remaining.count() == 0 && (_batch == NULL || rd_kafka_messages_count(_batch) == 0)) {
	return std::nullopt;
      }
    }
  }

  void
  ShareReceiver::doAcknowledge(const anch::msg::Delivery& delivery) {
    const ShareToken& token = std::any_cast<const ShareToken&>(tokenOf(delivery));
    settle(token, RD_KAFKA_SHARE_ACKNOWLEDGE_TYPE_ACCEPT);
  }

  void
  ShareReceiver::doReject(const anch::msg::Delivery& delivery, bool requeue) {
    const ShareToken& token = std::any_cast<const ShareToken&>(tokenOf(delivery));
    if(requeue) {
      settle(token, RD_KAFKA_SHARE_ACKNOWLEDGE_TYPE_RELEASE);
    } else {
      deadLetter(*_core, delivery.message(), _topic, token.partition, token.offset);
      settle(token, RD_KAFKA_SHARE_ACKNOWLEDGE_TYPE_ACCEPT);
    }
  }

  void
  ShareReceiver::doClose() {
    if(_consumer == NULL) {
      return;
    }
    // Messages which are not processed are released: delivered again without waiting for their lock expiration
    for(const auto& [partition, offset] : _pending) {
      acknowledge(partition, offset, RD_KAFKA_SHARE_ACKNOWLEDGE_TYPE_RELEASE);
    }
    _pending.clear();
    while(_batch != NULL && _next < rd_kafka_messages_count(_batch)) {
      rd_kafka_message_t* record = rd_kafka_messages_get(_batch, _next++);
      if(record->err == RD_KAFKA_RESP_ERR_NO_ERROR) {
	acknowledge(record->partition, record->offset, RD_KAFKA_SHARE_ACKNOWLEDGE_TYPE_RELEASE);
      }
    }
    rd_kafka_error_t* error = rd_kafka_share_consumer_close(_consumer);
    if(error != NULL) {
      logger().warn("Kafka share consumer of ", _topic, ": ", rd_kafka_error_string(error));
      rd_kafka_error_destroy(error);
    }
    if(_batch != NULL) {
      rd_kafka_messages_destroy(_batch);
      _batch = NULL;
    }
    rd_kafka_share_destroy(_consumer);
    _consumer = NULL;
  }

  void
  ShareReceiver::settle(const ShareToken& token, rd_kafka_share_AcknowledgeType_t type) {
    if(_pending.erase({token.partition, token.offset}) == 0) {
      return;
    }
    acknowledge(token.partition, token.offset, type);
    rd_kafka_error_t* error = rd_kafka_share_commit_async(_consumer);
    if(error != NULL) {
      logger().warn("Kafka share consumer of ", _topic, ": ", rd_kafka_error_string(error));
      rd_kafka_error_destroy(error);
    }
  }

  void
  ShareReceiver::acknowledge(int32_t partition, int64_t offset, rd_kafka_share_AcknowledgeType_t type) {
    const rd_kafka_resp_err_t error = rd_kafka_share_acknowledge_offset(_consumer, _topic.data(), partition, offset,
									type);
    if(error != RD_KAFKA_RESP_ERR_NO_ERROR) {
      logger().warn("Kafka share consumer of ", _topic, ": message ", offset, " of partition ", partition,
		    " not acknowledged: ", describe(error));
    }
  }

#endif // ANCH_MSG_KAFKA_SHARE
}

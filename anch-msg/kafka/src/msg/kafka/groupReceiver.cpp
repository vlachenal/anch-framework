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

  GroupReceiver::GroupReceiver(std::shared_ptr<Core> core, const anch::msg::Source& source,
			       anch::msg::Acknowledge acknowledge):
    anch::msg::Receiver(source, acknowledge, anch::msg::kafka::capabilities(core->settings.queues)),
    _core(std::move(core)), _topic(), _group(), _temporary(false), _starts(), _commit(true), _consumer(NULL),
    _partitions(), _lastId(0) {
    if(const anch::msg::Queue* queue = std::get_if<anch::msg::Queue>(&source)) {
      _topic = queue->name;
      _group = _core->group("queue." + queue->name);
      _core->ensureTopic(_topic);
    } else {
      const anch::msg::Subscription& subscription = std::get<anch::msg::Subscription>(source);
      _topic = subscription.topic.name;
      _temporary = subscription.name.empty();
      _commit = !_temporary;
      _group = _temporary ? _core->group("anch.temporary." + std::string(anch::UUID::random()))
			  : _core->group(_topic + '.' + subscription.name);
      _core->ensureTopic(_topic);
      // Messages sent from now on: end of partitions, used when the group has no committed offset
      _starts = _core->ends(_topic);
    }
    std::vector<std::pair<std::string, std::string>> properties = {
      {"group.id", _group},
      {"auto.offset.reset", "earliest"},
      {"enable.auto.commit", _commit ? "true" : "false"},
      {"enable.auto.offset.store", "false"}
    };
      #if RD_KAFKA_VERSION >= 0x020a0000
    // Consumer rebalance protocol (KIP-848, Kafka 4.0): assignments in a few hundred milliseconds
    properties.emplace_back("group.protocol", "consumer");
      #endif
    rd_kafka_conf_t* conf = makeConf(_core->settings, properties);
    rd_kafka_conf_set_rebalance_cb(conf, &GroupReceiver::rebalance);
    rd_kafka_conf_set_opaque(conf, this);
    char error[512];
    _consumer = rd_kafka_new(RD_KAFKA_CONSUMER, conf, error, sizeof(error));
    if(_consumer == NULL) {
      rd_kafka_conf_destroy(conf);
      throw MsgException("Unable to create Kafka consumer of " + anch::msg::toString(source) + ": " + error);
    }
    rd_kafka_poll_set_consumer(_consumer);
    PartitionList topics;
    topics.add(_topic, RD_KAFKA_PARTITION_UA, RD_KAFKA_OFFSET_INVALID);
    const rd_kafka_resp_err_t res = rd_kafka_subscribe(_consumer, topics.list);
    if(res != RD_KAFKA_RESP_ERR_NO_ERROR) {
      rd_kafka_destroy(_consumer);
      throw MsgException("Unable to subscribe to Kafka topic " + _topic + ": " + describe(res));
    }
  }

  GroupReceiver::~GroupReceiver() noexcept {
    close();
  }

  std::optional<anch::msg::Delivery>
  GroupReceiver::doReceive(std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while(true) {
      const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
	deadline - std::chrono::steady_clock::now());
      rd_kafka_message_t* record = rd_kafka_consumer_poll(_consumer, static_cast<int>(std::max(remaining.count(),
											       int64_t{0})));
      if(record == NULL) {
	if(remaining.count() <= 0) {
	  checkFatal();
	  return std::nullopt;
	}
	continue;
      }
      if(record->err != RD_KAFKA_RESP_ERR_NO_ERROR) {
	const std::string description = rd_kafka_message_errstr(record);
	rd_kafka_message_destroy(record);
	checkFatal();
	logger().warn("Kafka consumer of ", _topic, ": ", description);
	continue;
      }
      const int32_t partition = record->partition;
      const int64_t offset = record->offset;
      Record received = decode(record);
      rd_kafka_message_destroy(record);
      Partition& state = _partitions[partition];
      const uint64_t id = ++_lastId;
      state.delivered.insert_or_assign(offset, Delivered{id, false});
      if(received.expired) {
	settle(partition, offset, id);
	continue;
      }
      auto count = state.deliveries.find(offset);
      const uint32_t deliveries = 1 + ((count == state.deliveries.end()) ? 0 : count->second);
      return makeDelivery(std::move(received.message), deliveries, GroupToken{partition, offset, id});
    }
  }

  void
  GroupReceiver::doAcknowledge(const anch::msg::Delivery& delivery) {
    const GroupToken& token = std::any_cast<const GroupToken&>(tokenOf(delivery));
    settle(token.partition, token.offset, token.id);
  }

  void
  GroupReceiver::doReject(const anch::msg::Delivery& delivery, bool requeue) {
    const GroupToken& token = std::any_cast<const GroupToken&>(tokenOf(delivery));
    if(!current(token)) {
      return;
    }
    if(!requeue) {
      deadLetter(*_core, delivery.message(), _topic, token.partition, token.offset);
      settle(token.partition, token.offset, token.id);
      return;
    }
    // Read again from this message: the following messages of the partition are delivered again too
    Partition& state = _partitions[token.partition];
    for(auto iter = state.delivered.lower_bound(token.offset) ; iter != state.delivered.end() ; ) {
      ++state.deliveries[iter->first];
      iter = state.delivered.erase(iter);
    }
    PartitionList position;
    position.add(_topic, token.partition, token.offset);
    rd_kafka_error_t* error = rd_kafka_seek_partitions(_consumer, position.list, COMMIT_TIMEOUT_MS);
    if(error == NULL && position.list->elems[0].err != RD_KAFKA_RESP_ERR_NO_ERROR) {
      throw MsgException("Unable to read again Kafka topic " + _topic + ": " + describe(position.list->elems[0].err));
    }
    if(error != NULL) {
      const std::string description = rd_kafka_error_string(error);
      rd_kafka_error_destroy(error);
      throw MsgException("Unable to read again Kafka topic " + _topic + ": " + description);
    }
  }

  void
  GroupReceiver::doClose() {
    if(_consumer == NULL) {
      return;
    }
    if(_commit) {
      rd_kafka_commit(_consumer, NULL, 0);
    }
    rd_kafka_consumer_close(_consumer);
    rd_kafka_destroy(_consumer);
    _consumer = NULL;
    if(_temporary) {
      _core->deleteGroup(_group, false);
    }
  }

  void
  GroupReceiver::checkFatal() {
    char error[512];
    if(rd_kafka_fatal_error(_consumer, error, sizeof(error)) != RD_KAFKA_RESP_ERR_NO_ERROR) {
      throw MsgException("Kafka consumer of " + _topic + ": " + error, true);
    }
  }

  bool
  GroupReceiver::current(const GroupToken& token) const {
    auto partition = _partitions.find(token.partition);
    if(partition == _partitions.end()) {
      return false;
    }
    auto delivered = partition->second.delivered.find(token.offset);
    return delivered != partition->second.delivered.end() && delivered->second.id == token.id
      && !delivered->second.settled;
  }

  void
  GroupReceiver::settle(int32_t partition, int64_t offset, uint64_t id) {
    if(!current(GroupToken{partition, offset, id})) {
      logger().debug("Kafka topic ", _topic, ": message ", offset, " of partition ", partition,
		     " is delivered again or its partition is not assigned anymore");
      return;
    }
    Partition& state = _partitions[partition];
    state.delivered[offset].settled = true;
    std::optional<int64_t> last;
    while(!state.delivered.empty() && state.delivered.begin()->second.settled) {
      last = state.delivered.begin()->first;
      state.deliveries.erase(*last);
      state.delivered.erase(state.delivered.begin());
    }
    if(last && _commit) {
      PartitionList position;
      position.add(_topic, partition, *last + 1);
      const rd_kafka_resp_err_t error = rd_kafka_offsets_store(_consumer, position.list);
      if(error != RD_KAFKA_RESP_ERR_NO_ERROR) {
	logger().debug("Kafka topic ", _topic, ": position of partition ", partition, " not stored: ",
		       describe(error));
      }
    }
  }

  void
  GroupReceiver::assign(rd_kafka_topic_partition_list_t* partitions) {
    if(!_starts.empty()) {
      // Subscriptions: partitions without committed offset start at the end they had when the receiver was created
      if(_commit) {
	rd_kafka_committed(_consumer, partitions, COMMIT_TIMEOUT_MS);
      }
      PartitionList started;
      for(int i = 0 ; i < partitions->cnt ; ++i) {
	rd_kafka_topic_partition_t& partition = partitions->elems[i];
	if(partition.offset < 0) {
	  auto start = _starts.find(partition.partition);
	  partition.offset = (start == _starts.end()) ? RD_KAFKA_OFFSET_BEGINNING : start->second;
	  if(start != _starts.end()) {
	    started.add(_topic, partition.partition, start->second);
	  }
	}
      }
      apply(partitions, true);
      if(_commit && started.list->cnt > 0) {
	// Durable subscription: keep its start for the next receivers
	const rd_kafka_resp_err_t error = rd_kafka_commit(_consumer, started.list, 0);
	if(error != RD_KAFKA_RESP_ERR_NO_ERROR) {
	  logger().warn("Kafka subscription ", _group, ": start position not committed: ", describe(error));
	}
      }
    } else {
      apply(partitions, true);
    }
    for(int i = 0 ; i < partitions->cnt ; ++i) {
      _partitions[partitions->elems[i].partition];
    }
  }

  void
  GroupReceiver::revoke(rd_kafka_topic_partition_list_t* partitions) {
    if(_commit) {
      rd_kafka_commit(_consumer, NULL, 0);
    }
    for(int i = 0 ; i < partitions->cnt ; ++i) {
      _partitions.erase(partitions->elems[i].partition);
    }
    apply(partitions, false);
  }

  void
  GroupReceiver::apply(rd_kafka_topic_partition_list_t* partitions, bool assigned) {
    if(std::string_view(rd_kafka_rebalance_protocol(_consumer)) == "COOPERATIVE") {
      rd_kafka_error_t* error = assigned ? rd_kafka_incremental_assign(_consumer, partitions)
					 : rd_kafka_incremental_unassign(_consumer, partitions);
      if(error != NULL) {
	logger().warn("Kafka consumer of ", _topic, ": ", rd_kafka_error_string(error));
	rd_kafka_error_destroy(error);
      }
    } else {
      rd_kafka_assign(_consumer, assigned ? partitions : NULL);
    }
  }

  void
  GroupReceiver::rebalance(rd_kafka_t*, rd_kafka_resp_err_t error, rd_kafka_topic_partition_list_t* partitions,
			   void* opaque) {
    GroupReceiver* receiver = static_cast<GroupReceiver*>(opaque);
    if(error == RD_KAFKA_RESP_ERR__ASSIGN_PARTITIONS) {
      receiver->assign(partitions);
    } else {
      receiver->revoke(partitions);
    }
  }

}

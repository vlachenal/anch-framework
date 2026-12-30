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

#include "msg/redis/detail.hpp"

namespace anch::msg::redis::detail {

  RedisReceiver::RedisReceiver(std::shared_ptr<SessionState> state, const anch::msg::Source& source,
			       anch::msg::Acknowledge acknowledge, std::string key, std::string group, std::string_view start,
			       bool temporary):
    anch::msg::Receiver(source, acknowledge, anch::msg::redis::capabilities()), _state(std::move(state)),
    _key(std::move(key)), _group(std::move(group)),
    _consumer(_state->settings->consumer + '.' + std::string(anch::UUID::random()).substr(0, 8)),
    _temporary(temporary), _buffer(), _outstanding(), _nextClaim(), _claimCursor("0-0") {
    Reply reply = _state->link.send({"XGROUP", "CREATE", _key, _group, std::string(start), "MKSTREAM"});
    if(reply->type == REDIS_REPLY_ERROR && !text(reply.get()).starts_with("BUSYGROUP")) {
      throw MsgException("Unable to create Redis consumer group " + _group + " of stream " + _key + ": "
			 + std::string(text(reply.get())));
    }
    _state->receivers.insert(this);
  }

  RedisReceiver::~RedisReceiver() noexcept {
    close();
  }

  void
  RedisReceiver::redeliver(Entry entry) {
    if(_state->features.nack) {
      // Given back to the group: delivered again at once, to any receiver
      _state->link.call({"XNACK", _key, _group, "FAIL", "IDS", "1", entry.id});
    } else {
      // Claimed again: delivery count of the server, delivered again by this receiver
      _state->link.call({"XCLAIM", _key, _group, _consumer, "0", entry.id});
      entry.deliveries = (entry.deliveries >= UINT32_MAX - 1) ? entry.deliveries : entry.deliveries + 1;
      _buffer.push_back(std::move(entry));
    }
  }

  std::optional<anch::msg::Delivery>
  RedisReceiver::doReceive(std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while(true) {
      while(!_buffer.empty()) {
	Entry entry = std::move(_buffer.front());
	_buffer.pop_front();
	Record record = decode(entry);
	if(record.expired) {
	  _state->link.call(acknowledgement(entry.id));
	  continue;
	}
	const uint32_t deliveries = entry.deliveries;
	const std::string id = entry.id;
	_outstanding.insert_or_assign(id, std::move(entry));
	return makeDelivery(std::move(record.message), deliveries, id);
      }
      const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
	deadline - std::chrono::steady_clock::now());
      fetch(std::max(remaining, std::chrono::milliseconds::zero()));
      if(_buffer.empty() && remaining.count() <= 0) {
	return std::nullopt;
      }
    }
  }

  void
  RedisReceiver::doAcknowledge(const anch::msg::Delivery& delivery) {
    auto iter = _outstanding.find(std::any_cast<const std::string&>(tokenOf(delivery)));
    if(iter == _outstanding.end()) {
      return;
    }
    Entry entry = std::move(iter->second);
    _outstanding.erase(iter);
    if(_state->transacted) {
      _state->pending.push_back(acknowledgement(entry.id));
      _state->acknowledged.emplace_back(this, std::move(entry));
    } else {
      _state->link.call(acknowledgement(entry.id));
    }
  }

  void
  RedisReceiver::doReject(const anch::msg::Delivery& delivery, bool requeue) {
    auto iter = _outstanding.find(std::any_cast<const std::string&>(tokenOf(delivery)));
    if(iter == _outstanding.end()) {
      return;
    }
    Entry entry = std::move(iter->second);
    _outstanding.erase(iter);
    if(requeue) {
      redeliver(std::move(entry));
      return;
    }
    std::vector<std::pair<std::string, std::string>> fields(entry.fields.begin(), entry.fields.end());
    fields.emplace_back(DEAD_LETTER_STREAM_FIELD, _key);
    fields.emplace_back(DEAD_LETTER_ID_FIELD, entry.id);
    std::vector<Command> commands{add(*_state->settings, _state->settings->key(_state->settings->deadLetterStream),
				      fields),
				  acknowledgement(entry.id)};
    if(_state->transacted) {
      _state->pending.insert(_state->pending.end(), commands.begin(), commands.end());
      _state->acknowledged.emplace_back(this, std::move(entry));
    } else {
      _state->execute(commands);
    }
  }

  void
  RedisReceiver::doClose() {
    _state->receivers.erase(this);
    std::erase_if(_state->acknowledged, [this](const auto& acknowledged) { return acknowledged.first == this; });
    try {
      if(_state->features.nack && (!_outstanding.empty() || !_buffer.empty())) {
	// Messages which are not processed are given back to the group, without counting a delivery
	Command command{"XNACK", _key, _group, "SILENT", "IDS",
			std::to_string(_outstanding.size() + _buffer.size())};
	for(const auto& [id, entry] : _outstanding) {
	  command.push_back(id);
	}
	for(const Entry& entry : _buffer) {
	  command.push_back(entry.id);
	}
	_state->link.call(command);
      }
      _outstanding.clear();
      _buffer.clear();
      if(_temporary) {
	_state->link.call({"XGROUP", "DESTROY", _key, _group});
      } else {
	// Consumer deleted only without pending messages: DELCONSUMER drops them (compatible commands: claimed by other
	// receivers after claim-idle)
	Reply pending = _state->link.call({"XPENDING", _key, _group, "-", "+", "1", _consumer});
	if(pending->type == REDIS_REPLY_ARRAY && pending->elements == 0) {
	  _state->link.call({"XGROUP", "DELCONSUMER", _key, _group, _consumer});
	}
      }
    } catch(const MsgException& error) {
      logger().warn("Redis receiver of ", _key, " (group ", _group, ") not closed cleanly: ", error.what());
    }
  }

  Command
  RedisReceiver::acknowledgement(const std::string& id) const {
    if(_state->features.ackDelete) {
      // Entry deleted when every group has acknowledged it
      return {"XACKDEL", _key, _group, "ACKED", "IDS", "1", id};
    }
    return {"XACK", _key, _group, id};
  }

  void
  RedisReceiver::fetch(std::chrono::milliseconds timeout) {
    if(!_state->features.nack && std::chrono::steady_clock::now() >= _nextClaim) {
      reclaim();
      _nextClaim = std::chrono::steady_clock::now() + std::min(_state->settings->claimIdle, CLAIM_PERIOD);
      if(!_buffer.empty()) {
	return;
      }
    }
    Command command{"XREADGROUP", "GROUP", _group, _consumer, "COUNT", std::to_string(_state->settings->prefetch)};
    if(timeout.count() > 0) {
      command.insert(command.end(), {"BLOCK", std::to_string(timeout.count())});
    }
    if(_state->features.nack) {
      // Messages given back to the group or not acknowledged by a stopped consumer, then new messages
      command.insert(command.end(), {"CLAIM", std::to_string(_state->settings->claimIdle.count())});
    }
    command.insert(command.end(), {"STREAMS", _key, ">"});
    _state->link.timeout(COMMAND_TIMEOUT + timeout);
    Reply reply = _state->link.send(command);
    _state->link.timeout(COMMAND_TIMEOUT);
    if(reply->type == REDIS_REPLY_ERROR) {
      const std::string error(text(reply.get()));
      throw MsgException("Redis XREADGROUP of " + _key + " (group " + _group + "): " + error,
			 error.starts_with("NOGROUP"));
    }
    if(reply->type != REDIS_REPLY_ARRAY && reply->type != REDIS_REPLY_MAP) {
      return;
    }
    for(std::size_t i = 0 ; i < reply->elements ; ++i) {
      // RESP2: [key, entries] arrays
      const redisReply* stream = reply->element[i];
      if(stream->type != REDIS_REPLY_ARRAY || stream->elements < 2) {
	continue;
      }
      const redisReply* entries = stream->element[1];
      for(std::size_t j = 0 ; j < entries->elements ; ++j) {
	if(std::optional<Entry> entry = parse(entries->element[j])) {
	  _buffer.push_back(std::move(*entry));
	}
      }
    }
  }

  void
  RedisReceiver::reclaim() {
    Reply reply = _state->link.call({"XAUTOCLAIM", _key, _group, _consumer,
				     std::to_string(_state->settings->claimIdle.count()), _claimCursor, "COUNT",
				     std::to_string(_state->settings->prefetch)});
    if(reply->type != REDIS_REPLY_ARRAY || reply->elements < 2) {
      return;
    }
    _claimCursor = std::string(text(reply->element[0]));
    const redisReply* entries = reply->element[1];
    for(std::size_t i = 0 ; i < entries->elements ; ++i) {
      std::optional<Entry> entry = parse(entries->element[i]);
      if(!entry) {
	continue;
      }
      // Delivery count of the server (incremented by the claim)
      Reply pending = _state->link.call({"XPENDING", _key, _group, entry->id, entry->id, "1"});
      if(pending->type == REDIS_REPLY_ARRAY && pending->elements == 1 && pending->element[0]->elements >= 4) {
	entry->deliveries = count(pending->element[0]->element[3]->integer);
      }
      _buffer.push_back(std::move(*entry));
    }
  }

}

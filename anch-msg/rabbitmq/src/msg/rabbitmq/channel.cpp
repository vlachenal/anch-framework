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

#include "msg/rabbitmq/detail.hpp"

namespace anch::msg::rabbitmq::detail {

  /*!
   * AMQP table builder: keeps keys and values alive
   */
  class Table {
  private:
    /*! Strings */
    std::deque<std::string> _strings;
    /*! Entries */
    std::vector<amqp_table_entry_t> _entries;

  public:
    /*!
     * Add a string entry
     *
     * \param key the key
     * \param value the value
     */
    void add(std::string_view key, std::string_view value) {
      amqp_table_entry_t entry;
      entry.key = bytes(_strings.emplace_back(key));
      entry.value.kind = AMQP_FIELD_KIND_UTF8;
      entry.value.value.bytes = bytes(_strings.emplace_back(value));
      _entries.push_back(entry);
    }

    /*!
     * Add an integer entry
     *
     * \param key the key
     * \param value the value
     */
    void add(std::string_view key, int64_t value) {
      amqp_table_entry_t entry;
      entry.key = bytes(_strings.emplace_back(key));
      entry.value.kind = AMQP_FIELD_KIND_I64;
      entry.value.value.i64 = value;
      _entries.push_back(entry);
    }

    /*!
     * AMQP table
     *
     * \return the table, valid while this builder lives and is not modified
     */
    amqp_table_t table() {
      amqp_table_t res;
      res.num_entries = static_cast<int>(_entries.size());
      res.entries = _entries.empty() ? NULL : _entries.data();
      return res;
    }
  };

  /*!
   * Integer value of a table entry
   *
   * \param value the value
   *
   * \return the value, if it is an integer
   */
  std::optional<int64_t>
  integerOf(const amqp_field_value_t& value) {
    switch(value.kind) {
    case AMQP_FIELD_KIND_I8:
      return value.value.i8;
    case AMQP_FIELD_KIND_U8:
      return value.value.u8;
    case AMQP_FIELD_KIND_I16:
      return value.value.i16;
    case AMQP_FIELD_KIND_U16:
      return value.value.u16;
    case AMQP_FIELD_KIND_I32:
      return value.value.i32;
    case AMQP_FIELD_KIND_U32:
      return value.value.u32;
    case AMQP_FIELD_KIND_I64:
      return value.value.i64;
    case AMQP_FIELD_KIND_U64:
      return static_cast<int64_t>(value.value.u64);
    default:
      return std::nullopt;
    }
  }

  uint32_t
  count(int64_t value) {
    if(value < 0) {
      return 0;
    }
    return value > UINT32_MAX - 2 ? UINT32_MAX - 2 : static_cast<uint32_t>(value);
  }

  Channel::Channel(const Settings& settings, bool transacted): _settings(settings), _state(amqp_new_connection()),
						       _open(false), _queues(), _exchanges(), _buffers() {
    if(_state == NULL) {
      throw MsgException("Unable to allocate AMQP connection", true);
    }
    try {
      amqp_socket_t* socket = _settings.tls ? tlsSocket() : amqp_tcp_socket_new(_state);
      if(socket == NULL) {
	throw MsgException("Unable to create AMQP socket", true);
      }
      const int status = amqp_socket_open(socket, _settings.host.data(), _settings.port);
      if(status != AMQP_STATUS_OK) {
	throw MsgException("Unable to connect to RabbitMQ " + _settings.host + ':' + std::to_string(_settings.port)
			   + ": " + amqp_error_string2(status), true);
      }
      check(amqp_login(_state, _settings.vhost.data(), 0, AMQP_DEFAULT_FRAME_SIZE, _settings.heartbeat,
		       AMQP_SASL_METHOD_PLAIN, _settings.user.data(), _settings.password.data()), "Login");
      amqp_channel_open(_state, CHANNEL);
      check(amqp_get_rpc_reply(_state), "Opening channel");
      amqp_basic_qos(_state, CHANNEL, 0, _settings.prefetch, 0);
      check(amqp_get_rpc_reply(_state), "Prefetch");
      if(transacted) {
	amqp_tx_select(_state, CHANNEL);
	check(amqp_get_rpc_reply(_state), "Starting transaction mode");
      }
      _open = true;
    } catch(...) {
      amqp_destroy_connection(_state);
      _state = NULL;
      throw;
    }
  }

  amqp_socket_t*
  Channel::tlsSocket() {
    amqp_socket_t* socket = amqp_ssl_socket_new(_state);
    if(socket == NULL) {
      throw MsgException("Unable to create AMQP TLS socket", true);
    }
    checkStatus(amqp_ssl_socket_set_ssl_versions(socket, AMQP_TLSv1_2, AMQP_TLSvLATEST), "TLS versions");
    if(_settings.tlsOptions.ca.empty()) {
      checkStatus(amqp_ssl_socket_enable_default_verify_paths(socket), "Loading system trusted authorities");
    } else {
      checkStatus(amqp_ssl_socket_set_cacert(socket, _settings.tlsOptions.ca.data()),
		  "Loading trusted authorities " + _settings.tlsOptions.ca);
    }
    if(!_settings.tlsOptions.key.empty()) {
      if(_settings.tlsOptions.keyPassword) {
	amqp_ssl_socket_set_key_passwd(socket, _settings.tlsOptions.keyPassword->data());
      }
      checkStatus(amqp_ssl_socket_set_key(socket, _settings.tlsOptions.certificate.data(),
					  _settings.tlsOptions.key.data()),
		  "Loading client certificate " + _settings.tlsOptions.certificate);
    }
    amqp_ssl_socket_set_verify_peer(socket, _settings.tlsOptions.verify ? 1 : 0);
    amqp_ssl_socket_set_verify_hostname(socket, _settings.tlsOptions.verify ? 1 : 0);
    return socket;
  }

  Channel::~Channel() noexcept {
    close();
  }

  void
  Channel::close() noexcept {
    if(_state == NULL) {
      return;
    }
    if(_open) {
      amqp_channel_close(_state, CHANNEL, AMQP_REPLY_SUCCESS);
      amqp_connection_close(_state, AMQP_REPLY_SUCCESS);
    }
    _open = false;
    amqp_destroy_connection(_state);
    _state = NULL;
  }

  bool
  Channel::isOpen() const noexcept {
    return _open;
  }

  const Settings&
  Channel::settings() const noexcept {
    return _settings;
  }

  void
  Channel::check(const amqp_rpc_reply_t& reply, std::string_view what) {
    if(reply.reply_type == AMQP_RESPONSE_NORMAL) {
      return;
    }
    _open = false;
    std::string error;
    switch(reply.reply_type) {
    case AMQP_RESPONSE_NONE:
      error = "missing reply";
      break;
    case AMQP_RESPONSE_LIBRARY_EXCEPTION:
      error = amqp_error_string2(reply.library_error);
      break;
    case AMQP_RESPONSE_SERVER_EXCEPTION:
      if(reply.reply.id == AMQP_CONNECTION_CLOSE_METHOD) {
	const amqp_connection_close_t* close = static_cast<const amqp_connection_close_t*>(reply.reply.decoded);
	error = "connection closed by the broker: " + std::to_string(close->reply_code) + ' ' + str(close->reply_text);
      } else if(reply.reply.id == AMQP_CHANNEL_CLOSE_METHOD) {
	const amqp_channel_close_t* close = static_cast<const amqp_channel_close_t*>(reply.reply.decoded);
	error = "channel closed by the broker: " + std::to_string(close->reply_code) + ' ' + str(close->reply_text);
      } else {
	error = "unexpected broker method " + std::to_string(reply.reply.id);
      }
      break;
    default:
      error = "unknown reply";
    }
    throw MsgException("RabbitMQ " + std::string(what) + ": " + error, true);
  }

  void
  Channel::checkStatus(int status, std::string_view what) {
    if(status != AMQP_STATUS_OK) {
      _open = false;
      throw MsgException("RabbitMQ " + std::string(what) + ": " + amqp_error_string2(status), true);
    }
  }

  void
  Channel::checkOpen() const {
    if(!_open) {
      throw MsgException("RabbitMQ session is not usable anymore", true);
    }
  }

  void
  Channel::declareQueue(std::string_view name) {
    if(_queues.contains(name)) {
      return;
    }
    Table arguments;
    arguments.add("x-max-priority", int64_t{9});
    if(name != _settings.deadLetterQueue) {
      declareQueue(_settings.deadLetterQueue);
      arguments.add("x-dead-letter-exchange", "");
      arguments.add("x-dead-letter-routing-key", _settings.deadLetterQueue);
    }
    if(_settings.queueExpires) {
      arguments.add("x-expires", *_settings.queueExpires);
    }
    amqp_queue_declare(_state, CHANNEL, bytes(name), 0, 1, 0, 0, arguments.table());
    check(amqp_get_rpc_reply(_state), "Declaring queue " + std::string(name));
    _queues.emplace(name);
  }

  void
  Channel::declareExchange(std::string_view name) {
    if(_exchanges.contains(name)) {
      return;
    }
    amqp_exchange_declare(_state, CHANNEL, bytes(name), bytes("fanout"), 0, 1, 0, 0, amqp_empty_table);
    check(amqp_get_rpc_reply(_state), "Declaring exchange " + std::string(name));
    _exchanges.emplace(name);
  }

  std::string
  Channel::subscriptionQueue(const anch::msg::Subscription& subscription) {
    return subscription.topic.name + '.' + subscription.name;
  }

  std::string
  Channel::declareSubscription(const anch::msg::Subscription& subscription) {
    declareExchange(subscription.topic.name);
    std::string queue;
    if(subscription.name.empty()) {
      declareQueue(_settings.deadLetterQueue);
      Table arguments;
      arguments.add("x-max-priority", int64_t{9});
      arguments.add("x-dead-letter-exchange", "");
      arguments.add("x-dead-letter-routing-key", _settings.deadLetterQueue);
      amqp_queue_declare_ok_t* res = amqp_queue_declare(_state, CHANNEL, amqp_empty_bytes, 0, 0, 1, 1,
							arguments.table());
      check(amqp_get_rpc_reply(_state), "Declaring temporary subscription to " + subscription.topic.name);
      queue = str(res->queue);
    } else {
      queue = subscriptionQueue(subscription);
      declareQueue(queue);
    }
    amqp_queue_bind(_state, CHANNEL, bytes(queue), bytes(subscription.topic.name), amqp_empty_bytes,
		    amqp_empty_table);
    check(amqp_get_rpc_reply(_state), "Binding " + queue + " to " + subscription.topic.name);
    return queue;
  }

  void
  Channel::deleteSubscription(const anch::msg::Subscription& subscription) {
    const std::string queue = subscriptionQueue(subscription);
    amqp_queue_delete(_state, CHANNEL, bytes(queue), 1, 0);
    check(amqp_get_rpc_reply(_state), "Deleting subscription " + queue);
    _queues.erase(queue);
  }

  void
  Channel::publish(std::string_view exchange, std::string_view routingKey, const anch::msg::Message& message,
		   uint8_t priority, const std::optional<std::chrono::milliseconds>& timeToLive, uint32_t deliveries) {
    checkOpen();
    Table headers;
    for(const auto& [key, value] : message.getProperties()) {
      headers.add(key, value);
    }
    const auto time = static_cast<std::chrono::system_clock::time_point>(message.getTimestamp());
    headers.add(TIMESTAMP_HEADER, anch::msg::driver::nanos(time));
    if(message.getGroupKey()) {
      headers.add(GROUP_KEY_HEADER, *message.getGroupKey());
    }
    if(deliveries > 0) {
      headers.add(DELIVERIES_HEADER, static_cast<int64_t>(deliveries));
    }
    const std::string id(message.getId());
    const std::string contentType = message.getContentType().toString();
    const std::string replyTo = message.getReplyTo() ? anch::msg::toString(*message.getReplyTo()) : std::string();
    const std::string expiration = timeToLive ? std::to_string(timeToLive->count()) : std::string();
    amqp_basic_properties_t properties;
    properties._flags = AMQP_BASIC_CONTENT_TYPE_FLAG | AMQP_BASIC_DELIVERY_MODE_FLAG | AMQP_BASIC_PRIORITY_FLAG
      | AMQP_BASIC_MESSAGE_ID_FLAG | AMQP_BASIC_TIMESTAMP_FLAG | AMQP_BASIC_HEADERS_FLAG;
    properties.content_type = bytes(contentType);
    properties.delivery_mode = _settings.persistent ? 2 : 1;
    properties.priority = priority;
    properties.message_id = bytes(id);
    properties.timestamp =
      static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::seconds>(time.time_since_epoch()).count());
    properties.headers = headers.table();
    if(message.getCorrelationId()) {
      properties._flags |= AMQP_BASIC_CORRELATION_ID_FLAG;
      properties.correlation_id = bytes(*message.getCorrelationId());
    }
    if(!replyTo.empty()) {
      properties._flags |= AMQP_BASIC_REPLY_TO_FLAG;
      properties.reply_to = bytes(replyTo);
    }
    if(!expiration.empty()) {
      properties._flags |= AMQP_BASIC_EXPIRATION_FLAG;
      properties.expiration = bytes(expiration);
    }
    checkStatus(amqp_basic_publish(_state, CHANNEL, bytes(exchange), bytes(routingKey), 0, 0, &properties,
				   bytes(message.getBody())), "Publishing message");
  }

  std::string
  Channel::consume(std::string_view queue, bool exclusive) {
    checkOpen();
    amqp_basic_consume_ok_t* res = amqp_basic_consume(_state, CHANNEL, bytes(queue), amqp_empty_bytes, 0, 0,
						      exclusive ? 1 : 0, amqp_empty_table);
    check(amqp_get_rpc_reply(_state), "Consuming " + std::string(queue));
    std::string tag = str(res->consumer_tag);
    _buffers[tag];
    return tag;
  }

  void
  Channel::cancel(const std::string& tag) {
    auto iter = _buffers.find(tag);
    if(iter == _buffers.end()) {
      return;
    }
    std::deque<Received> buffered = std::move(iter->second);
    _buffers.erase(iter);
    if(!_open) {
      return;
    }
    amqp_basic_cancel(_state, CHANNEL, bytes(tag));
    check(amqp_get_rpc_reply(_state), "Cancelling consumer");
    for(const Received& received : buffered) {
      reject(received.tag, true);
    }
  }

  void
  Channel::acknowledge(uint64_t tag) {
    checkOpen();
    checkStatus(amqp_basic_ack(_state, CHANNEL, tag, 0), "Acknowledging message");
  }

  void
  Channel::reject(uint64_t tag, bool requeue) {
    checkOpen();
    checkStatus(amqp_basic_reject(_state, CHANNEL, tag, requeue ? 1 : 0), "Rejecting message");
  }

  void
  Channel::commit() {
    checkOpen();
    amqp_tx_commit(_state, CHANNEL);
    check(amqp_get_rpc_reply(_state), "Commit");
  }

  void
  Channel::rollback() {
    checkOpen();
    amqp_tx_rollback(_state, CHANNEL);
    check(amqp_get_rpc_reply(_state), "Rollback");
  }

  std::optional<Received>
  Channel::receive(const std::string& tag, std::chrono::milliseconds timeout) {
    checkOpen();
    auto own = _buffers.find(tag);
    if(own != _buffers.end() && !own->second.empty()) {
      Received received = std::move(own->second.front());
      own->second.pop_front();
      return received;
    }
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while(true) {
      const auto remaining =
	std::max(std::chrono::duration_cast<std::chrono::microseconds>(deadline - std::chrono::steady_clock::now()),
		 std::chrono::microseconds::zero());
      timeval wait;
      wait.tv_sec = static_cast<time_t>(remaining.count() / 1000000);
      wait.tv_usec = static_cast<suseconds_t>(remaining.count() % 1000000);
      amqp_maybe_release_buffers(_state);
      amqp_envelope_t envelope;
      amqp_rpc_reply_t reply = amqp_consume_message(_state, &envelope, &wait, 0);
      if(reply.reply_type == AMQP_RESPONSE_NORMAL) {
	const std::string consumer = str(envelope.consumer_tag);
	Received received = decode(envelope);
	amqp_destroy_envelope(&envelope);
	if(consumer == tag) {
	  return received;
	}
	auto other = _buffers.find(consumer);
	if(other == _buffers.end()) {
	  reject(received.tag, true);  // Cancelled consumer
	} else {
	  other->second.push_back(std::move(received));
	}
      } else if(reply.reply_type == AMQP_RESPONSE_LIBRARY_EXCEPTION && reply.library_error == AMQP_STATUS_TIMEOUT) {
	return std::nullopt;
      } else if(reply.reply_type == AMQP_RESPONSE_LIBRARY_EXCEPTION
		&& reply.library_error == AMQP_STATUS_UNEXPECTED_STATE) {
	handleFrame();
      } else {
	check(reply, "Receiving message");
      }
      if(std::chrono::steady_clock::now() >= deadline) {
	return std::nullopt;
      }
    }
  }

  void
  Channel::handleFrame() {
    amqp_frame_t frame;
    checkStatus(amqp_simple_wait_frame(_state, &frame), "Reading frame");
    if(frame.frame_type != AMQP_FRAME_METHOD) {
      return;
    }
    switch(frame.payload.method.id) {
    case AMQP_BASIC_RETURN_METHOD:
      {
	amqp_message_t message;
	check(amqp_read_message(_state, frame.channel, &message, 0), "Reading returned message");
	amqp_destroy_message(&message);
      }
      break;
    case AMQP_CHANNEL_CLOSE_METHOD:
      {
	_open = false;
	const amqp_channel_close_t* close = static_cast<const amqp_channel_close_t*>(frame.payload.method.decoded);
	throw MsgException("RabbitMQ channel closed by the broker: " + std::to_string(close->reply_code) + ' '
			   + str(close->reply_text), true);
      }
    case AMQP_CONNECTION_CLOSE_METHOD:
      {
	_open = false;
	const amqp_connection_close_t* close = static_cast<const amqp_connection_close_t*>(frame.payload.method.decoded);
	throw MsgException("RabbitMQ connection closed by the broker: " + std::to_string(close->reply_code) + ' '
			   + str(close->reply_text), true);
      }
    default:
      break;  // basic.cancel of a deleted queue, ...
    }
  }

  Received
  Channel::decode(const amqp_envelope_t& envelope) {
    const amqp_basic_properties_t& properties = envelope.message.properties;
    std::optional<anch::codec::MediaType> contentType;
    if(properties._flags & AMQP_BASIC_CONTENT_TYPE_FLAG) {
      contentType = anch::codec::MediaType::parse(str(properties.content_type));
    }
    anch::msg::Message message(str(envelope.message.body),
			       contentType.value_or(anch::codec::MediaType("application", "octet-stream")));
    if(properties._flags & AMQP_BASIC_MESSAGE_ID_FLAG) {
      try {
	message.setId(anch::UUID(str(properties.message_id)));
      } catch(const std::invalid_argument&) {
	// Not sent by AnCH: identifier is not a UUID
      }
    }
    if(properties._flags & AMQP_BASIC_TIMESTAMP_FLAG) {
      message.setTimestamp(anch::date::DateTime(std::chrono::system_clock::time_point(
	std::chrono::seconds(static_cast<int64_t>(properties.timestamp)))));
    }
    if(properties._flags & AMQP_BASIC_CORRELATION_ID_FLAG) {
      message.setCorrelationId(str(properties.correlation_id));
    }
    if(properties._flags & AMQP_BASIC_REPLY_TO_FLAG) {
      const std::string replyTo = str(properties.reply_to);
      if(replyTo.starts_with("topic:")) {
	message.setReplyTo(anch::msg::Topic{replyTo.substr(6)});
      } else if(replyTo.starts_with("queue:")) {
	message.setReplyTo(anch::msg::Queue{replyTo.substr(6)});
      } else {
	message.setReplyTo(anch::msg::Queue{replyTo});
      }
    }
    uint32_t previous = 0;
    std::optional<int64_t> deliveryCount;
    if(properties._flags & AMQP_BASIC_HEADERS_FLAG) {
      for(int i = 0 ; i < properties.headers.num_entries ; ++i) {
	const amqp_table_entry_t& entry = properties.headers.entries[i];
	const std::string key = str(entry.key);
	if(key == TIMESTAMP_HEADER) {
	  if(std::optional<int64_t> nanos = integerOf(entry.value)) {
	    message.setTimestamp(anch::date::DateTime(std::chrono::system_clock::time_point(
	      std::chrono::duration_cast<std::chrono::system_clock::duration>(std::chrono::nanoseconds(*nanos)))));
	  }
	} else if(key == DELIVERIES_HEADER) {
	  previous = count(integerOf(entry.value).value_or(0));
	} else if(key == DELIVERY_COUNT_HEADER) {
	  deliveryCount = integerOf(entry.value);
	} else if(entry.value.kind == AMQP_FIELD_KIND_UTF8 || entry.value.kind == AMQP_FIELD_KIND_BYTES) {
	  if(key == GROUP_KEY_HEADER) {
	    message.setGroupKey(str(entry.value.value.bytes));
	  } else if(!key.starts_with(RESERVED_PREFIX)) {
	    message.setProperty(key, str(entry.value.value.bytes));
	  }
	}
      }
    }
    // Deliveries before the last publication, then: without exact count (classic queues), a message delivered
    // again by the broker counts for one more delivery
    uint32_t deliveries = previous + 1 + (envelope.redelivered ? 1 : 0);
    if(deliveryCount) {
      deliveries = std::max(deliveries, previous + 1 + count(*deliveryCount));
    }
    const uint8_t priority = (properties._flags & AMQP_BASIC_PRIORITY_FLAG) ? properties.priority : uint8_t{4};
    return Received{envelope.delivery_tag, deliveries, priority, std::move(message)};
  }

}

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
#include "msg/rabbitmq.hpp"

#include "msg/msgException.hpp"
#include "msg/receiver.hpp"
#include "msg/session.hpp"

#include <rabbitmq-c/amqp.h>
#include <rabbitmq-c/framing.h>
#include <rabbitmq-c/ssl_socket.h>
#include <rabbitmq-c/tcp_socket.h>

#include "log/loggerFactory.hpp"

#include <chrono>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <sys/time.h>

using anch::msg::Capability;
using anch::msg::ConnectionConfiguration;
using anch::msg::MsgException;


namespace anch::msg::rabbitmq::detail {

  /*! The only channel of each AMQP connection */
  constexpr amqp_channel_t CHANNEL = 1;

  /*! Header: sending instant in nanoseconds (AMQP timestamp is in seconds) */
  const std::string TIMESTAMP_HEADER("x-anch-timestamp");

  /*! Header: ordering key */
  const std::string GROUP_KEY_HEADER("x-anch-group-key");

  /*! Header: number of deliveries of a message published again after a reject */
  const std::string DELIVERIES_HEADER("x-anch-deliveries");

  /*! Header: delivery count of quorum queues */
  const std::string DELIVERY_COUNT_HEADER("x-delivery-count");

  /*!
   * AMQP bytes of a string (not copied)
   *
   * \param value the string
   *
   * \return the bytes
   */
  amqp_bytes_t
  bytes(std::string_view value) {
    amqp_bytes_t res;
    res.len = value.size();
    res.bytes = const_cast<char*>(value.data());
    return res;
  }

  /*!
   * String of AMQP bytes
   *
   * \param value the bytes
   *
   * \return the string
   */
  std::string
  str(amqp_bytes_t value) {
    if(value.bytes == NULL) {
      return std::string();
    }
    return std::string(static_cast<const char*>(value.bytes), value.len);
  }

  /*!
   * Integer parameter
   *
   * \param configuration the configuration
   * \param key the parameter key
   * \param defaultValue the default value
   * \param max the maximum value
   *
   * \return the value
   */
  int64_t
  integer(const ConnectionConfiguration& configuration, std::string_view key, int64_t defaultValue, int64_t max) {
    std::optional<std::string_view> value = configuration.parameter(key);
    if(!value) {
      return defaultValue;
    }
    try {
      std::size_t end = 0;
      const long long res = std::stoll(std::string(*value), &end);
      if(end != value->size() || res < 0 || res > max) {
	throw std::invalid_argument("out of range");
      }
      return res;
    } catch(const std::exception&) {
      throw MsgException("Messaging configuration " + configuration.name + ": invalid " + std::string(key) + " '"
			 + std::string(*value) + "'");
    }
  }

  /*!
   * RabbitMQ connection settings
   */
  struct Settings {
    /*! Broker host */
    std::string host;
    /*! Broker port */
    int port;
    /*! User */
    std::string user;
    /*! Password */
    std::string password;
    /*! Virtual host */
    std::string vhost;
    /*! Prefetch count */
    uint16_t prefetch;
    /*! Heartbeat in seconds */
    int heartbeat;
    /*! Persistent messages */
    bool persistent;
    /*! Dead letter queue */
    std::string deadLetterQueue;
    /*! Unused queues expiration */
    std::optional<int64_t> queueExpires;
    /*! \c true for amqps */
    bool tls;
    /*! Trusted authorities file (system store when empty) */
    std::string tlsCa;
    /*! Client certificate file (mutual authentication) */
    std::string tlsCert;
    /*! Client key file (mutual authentication) */
    std::string tlsKey;
    /*! Client key password */
    std::optional<std::string> tlsKeyPassword;
    /*! \c true to check the broker certificate and host name */
    bool tlsVerify;

    /*!
     * Read settings
     *
     * \param configuration the connection configuration
     *
     * \return the settings
     */
    static Settings of(const ConnectionConfiguration& configuration) {
      Settings settings;
      std::string url(configuration.parameter("url").value_or("amqp://guest:guest@localhost:5672/"));
      std::vector<char> buffer(url.begin(), url.end());
      buffer.push_back('\0');
      amqp_connection_info info;
      if(amqp_parse_url(buffer.data(), &info) != AMQP_STATUS_OK) {
	throw MsgException("Messaging configuration " + configuration.name + ": invalid URL " + url);
      }
      settings.host = info.host;
      settings.port = info.port;
      settings.user = info.user;
      settings.password = info.password;
      settings.vhost = (info.vhost == NULL || *info.vhost == '\0') ? "/" : info.vhost;
      settings.prefetch = static_cast<uint16_t>(integer(configuration, "prefetch", 10, 65535));
      settings.heartbeat = static_cast<int>(integer(configuration, "heartbeat", 0, 65535));
      const std::string persistent(configuration.parameter("persistent").value_or("true"));
      if(persistent != "true" && persistent != "false") {
	throw MsgException("Messaging configuration " + configuration.name + ": invalid persistent '" + persistent + "'");
      }
      settings.persistent = (persistent == "true");
      settings.deadLetterQueue = configuration.parameter("dead-letter-queue").value_or("anch.msg.dead-letter");
      if(configuration.parameter("queue-expires")) {
	settings.queueExpires = integer(configuration, "queue-expires", 0, INT32_MAX);
      }
      settings.tls = (info.ssl != 0);
      settings.tlsCa = configuration.parameter("tls-ca").value_or("");
      settings.tlsCert = configuration.parameter("tls-cert").value_or("");
      settings.tlsKey = configuration.parameter("tls-key").value_or("");
      if(std::optional<std::string_view> password = configuration.parameter("tls-key-password")) {
	settings.tlsKeyPassword = std::string(*password);
      }
      const std::string verify(configuration.parameter("tls-verify").value_or("true"));
      if(verify != "true" && verify != "false") {
	throw MsgException("Messaging configuration " + configuration.name + ": invalid tls-verify '" + verify + "'");
      }
      settings.tlsVerify = (verify == "true");
      if(!settings.tls) {
	for(const auto& [key, value] : configuration.parameters) {
	  if(key.starts_with("tls-")) {
	    throw MsgException("Messaging configuration " + configuration.name + ": " + key + " needs an amqps URL");
	  }
	}
      }
      if(settings.tlsCert.empty() != settings.tlsKey.empty()) {
	throw MsgException("Messaging configuration " + configuration.name + ": tls-cert and tls-key go together");
      }
      if(settings.tlsKeyPassword && settings.tlsKey.empty()) {
	throw MsgException("Messaging configuration " + configuration.name + ": tls-key-password needs tls-key");
      }
      if(settings.tls && !settings.tlsVerify) {
	anch::log::LoggerFactory::getLogger("anch::msg::rabbitmq")
	  .warn("Messaging configuration ", configuration.name, ": broker certificate is not checked (tls-verify=false)");
      }
      return settings;
    }
  };

  /*!
   * Received message
   */
  struct Received {
    /*! Delivery tag */
    uint64_t tag;
    /*! Delivery count */
    uint32_t deliveryCount;
    /*! Priority */
    uint8_t priority;
    /*! Message */
    anch::msg::Message message;
  };

  /*!
   * Delivery token
   */
  struct Token {
    /*! Delivery tag */
    uint64_t tag;
    /*! Delivery count */
    uint32_t deliveryCount;
    /*! Priority */
    uint8_t priority;
  };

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

  /*!
   * Delivery count from a 32 bits counter
   *
   * \param value the value
   *
   * \return the value, bounded
   */
  uint32_t
  count(int64_t value) {
    if(value < 0) {
      return 0;
    }
    return value > UINT32_MAX - 2 ? UINT32_MAX - 2 : static_cast<uint32_t>(value);
  }

  /*!
   * AMQP connection with one channel, shared by a session and its receivers
   */
  class Channel {
  private:
    /*! Settings */
    Settings _settings;
    /*! AMQP connection */
    amqp_connection_state_t _state;
    /*! \c true while the channel is usable */
    bool _open;
    /*! Declared queues */
    std::set<std::string, std::less<>> _queues;
    /*! Declared exchanges */
    std::set<std::string, std::less<>> _exchanges;
    /*! Received messages of other consumers, by consumer tag */
    std::map<std::string, std::deque<Received>, std::less<>> _buffers;

  public:
    /*!
     * \ref Channel constructor: connects to the broker
     *
     * \param settings the settings
     * \param transacted \c true for a transacted channel
     */
    Channel(const Settings& settings, bool transacted): _settings(settings), _state(amqp_new_connection()),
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

    /*!
     * Create and configure a TLS socket
     *
     * \return the socket
     *
     * \throw anch::msg::MsgException when the certificates can not be loaded
     */
    amqp_socket_t* tlsSocket() {
      amqp_socket_t* socket = amqp_ssl_socket_new(_state);
      if(socket == NULL) {
	throw MsgException("Unable to create AMQP TLS socket", true);
      }
      checkStatus(amqp_ssl_socket_set_ssl_versions(socket, AMQP_TLSv1_2, AMQP_TLSvLATEST), "TLS versions");
      if(_settings.tlsCa.empty()) {
	checkStatus(amqp_ssl_socket_enable_default_verify_paths(socket), "Loading system trusted authorities");
      } else {
	checkStatus(amqp_ssl_socket_set_cacert(socket, _settings.tlsCa.data()),
		    "Loading trusted authorities " + _settings.tlsCa);
      }
      if(!_settings.tlsKey.empty()) {
	if(_settings.tlsKeyPassword) {
	  amqp_ssl_socket_set_key_passwd(socket, _settings.tlsKeyPassword->data());
	}
	checkStatus(amqp_ssl_socket_set_key(socket, _settings.tlsCert.data(), _settings.tlsKey.data()),
		    "Loading client certificate " + _settings.tlsCert);
      }
      amqp_ssl_socket_set_verify_peer(socket, _settings.tlsVerify ? 1 : 0);
      amqp_ssl_socket_set_verify_hostname(socket, _settings.tlsVerify ? 1 : 0);
      return socket;
    }

    /*!
     * \ref Channel destructor
     */
    ~Channel() noexcept {
      close();
    }

    /*!
     * Close the connection
     */
    void close() noexcept {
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

    /*!
     * Open status getter
     *
     * \return \c true while the channel is usable
     */
    bool isOpen() const noexcept {
      return _open;
    }

    /*!
     * Settings getter
     *
     * \return the settings
     */
    const Settings& settings() const noexcept {
      return _settings;
    }

    /*!
     * Check an RPC reply
     *
     * \param reply the reply
     * \param what the operation
     *
     * \throw anch::msg::MsgException (fatal) when the reply is an error: channel can not be used anymore
     */
    void check(const amqp_rpc_reply_t& reply, std::string_view what) {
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

    /*!
     * Check a status
     *
     * \param status the status
     * \param what the operation
     *
     * \throw anch::msg::MsgException (fatal) when the status is an error
     */
    void checkStatus(int status, std::string_view what) {
      if(status != AMQP_STATUS_OK) {
	_open = false;
	throw MsgException("RabbitMQ " + std::string(what) + ": " + amqp_error_string2(status), true);
      }
    }

    /*!
     * Check that the channel is usable
     */
    void checkOpen() const {
      if(!_open) {
	throw MsgException("RabbitMQ session is not usable anymore", true);
      }
    }

    /*!
     * Declare a queue
     *
     * \param name the queue name
     */
    void declareQueue(std::string_view name) {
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

    /*!
     * Declare a topic exchange
     *
     * \param name the topic name
     */
    void declareExchange(std::string_view name) {
      if(_exchanges.contains(name)) {
	return;
      }
      amqp_exchange_declare(_state, CHANNEL, bytes(name), bytes("fanout"), 0, 1, 0, 0, amqp_empty_table);
      check(amqp_get_rpc_reply(_state), "Declaring exchange " + std::string(name));
      _exchanges.emplace(name);
    }

    /*!
     * Durable subscription queue name
     *
     * \param subscription the subscription
     *
     * \return the queue name
     */
    static std::string subscriptionQueue(const anch::msg::Subscription& subscription) {
      return subscription.topic.name + '.' + subscription.name;
    }

    /*!
     * Declare the queue of a subscription and bind it to its topic
     *
     * \param subscription the subscription
     *
     * \return the queue name
     */
    std::string declareSubscription(const anch::msg::Subscription& subscription) {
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

    /*!
     * Delete the queue of a durable subscription when it has no consumer
     *
     * \param subscription the subscription
     */
    void deleteSubscription(const anch::msg::Subscription& subscription) {
      const std::string queue = subscriptionQueue(subscription);
      amqp_queue_delete(_state, CHANNEL, bytes(queue), 1, 0);
      check(amqp_get_rpc_reply(_state), "Deleting subscription " + queue);
      _queues.erase(queue);
    }

    /*!
     * Publish a message
     *
     * \param exchange the exchange (empty for queues)
     * \param routingKey the routing key (queue name)
     * \param message the message
     * \param priority the priority
     * \param timeToLive the time to live
     * \param deliveries the number of deliveries of a message published again
     */
    void publish(std::string_view exchange, std::string_view routingKey, const anch::msg::Message& message,
		 uint8_t priority, const std::optional<std::chrono::milliseconds>& timeToLive, uint32_t deliveries) {
      checkOpen();
      Table headers;
      for(const auto& [key, value] : message.getProperties()) {
	headers.add(key, value);
      }
      const auto time = static_cast<std::chrono::system_clock::time_point>(message.getTimestamp());
      headers.add(TIMESTAMP_HEADER,
		  static_cast<int64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(time.time_since_epoch()).count()));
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
      properties.timestamp = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::seconds>(time.time_since_epoch()).count());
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

    /*!
     * Start consuming a queue
     *
     * \param queue the queue
     * \param exclusive \c true for the only consumer of the queue
     *
     * \return the consumer tag
     */
    std::string consume(std::string_view queue, bool exclusive) {
      checkOpen();
      amqp_basic_consume_ok_t* res = amqp_basic_consume(_state, CHANNEL, bytes(queue), amqp_empty_bytes, 0, 0,
							exclusive ? 1 : 0, amqp_empty_table);
      check(amqp_get_rpc_reply(_state), "Consuming " + std::string(queue));
      std::string tag = str(res->consumer_tag);
      _buffers[tag];
      return tag;
    }

    /*!
     * Stop consuming: buffered messages are delivered again
     *
     * \param tag the consumer tag
     */
    void cancel(const std::string& tag) {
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

    /*!
     * Acknowledge a message
     *
     * \param tag the delivery tag
     */
    void acknowledge(uint64_t tag) {
      checkOpen();
      checkStatus(amqp_basic_ack(_state, CHANNEL, tag, 0), "Acknowledging message");
    }

    /*!
     * Reject a message
     *
     * \param tag the delivery tag
     * \param requeue \c true to deliver it again
     */
    void reject(uint64_t tag, bool requeue) {
      checkOpen();
      checkStatus(amqp_basic_reject(_state, CHANNEL, tag, requeue ? 1 : 0), "Rejecting message");
    }

    /*!
     * Commit the transaction
     */
    void commit() {
      checkOpen();
      amqp_tx_commit(_state, CHANNEL);
      check(amqp_get_rpc_reply(_state), "Commit");
    }

    /*!
     * Roll back the transaction
     */
    void rollback() {
      checkOpen();
      amqp_tx_rollback(_state, CHANNEL);
      check(amqp_get_rpc_reply(_state), "Rollback");
    }

    /*!
     * Receive a message of a consumer: messages of other consumers of the channel are buffered
     *
     * \param tag the consumer tag
     * \param timeout the maximum waiting time
     *
     * \return the message, if any
     */
    std::optional<Received> receive(const std::string& tag, std::chrono::milliseconds timeout) {
      checkOpen();
      auto own = _buffers.find(tag);
      if(own != _buffers.end() && !own->second.empty()) {
	Received received = std::move(own->second.front());
	own->second.pop_front();
	return received;
      }
      const auto deadline = std::chrono::steady_clock::now() + timeout;
      while(true) {
	const auto remaining = std::max(std::chrono::duration_cast<std::chrono::microseconds>(deadline - std::chrono::steady_clock::now()),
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

  private:
    /*!
     * Handle a frame which is not a message delivery
     */
    void handleFrame() {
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

    /*!
     * Decode a delivery
     *
     * \param envelope the delivery
     *
     * \return the received message
     */
    static Received decode(const amqp_envelope_t& envelope) {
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
	    } else if(!key.starts_with("x-anch-")) {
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
  };

  /*!
   * RabbitMQ receiver
   */
  class RabbitMQReceiver: public anch::msg::Receiver {
  private:
    /*! Session channel */
    std::shared_ptr<Channel> _channel;
    /*! Consumed queue */
    std::string _queue;
    /*! Consumer tag */
    std::string _tag;
    /*! Delivery tags which are not settled */
    std::set<uint64_t> _pending;

  public:
    /*!
     * \ref RabbitMQReceiver constructor
     *
     * \param channel the session channel
     * \param queue the consumed queue
     * \param exclusive \c true for the only consumer of the queue
     * \param source the source
     * \param acknowledge the acknowledgement mode
     */
    RabbitMQReceiver(std::shared_ptr<Channel> channel, std::string queue, bool exclusive,
		     const anch::msg::Source& source, anch::msg::Acknowledge acknowledge):
      anch::msg::Receiver(source, acknowledge, anch::msg::rabbitmq::capabilities()),
      _channel(std::move(channel)),
      _queue(std::move(queue)),
      _tag(),
      _pending() {
      _tag = _channel->consume(_queue, exclusive);
    }

    /*!
     * \ref RabbitMQReceiver destructor
     */
    ~RabbitMQReceiver() noexcept override {
      try {
	close();
      } catch(...) {
	// Connection lost: the broker delivers the messages again
      }
    }

  protected:
    std::optional<anch::msg::Delivery> doReceive(std::chrono::milliseconds timeout) override {
      std::optional<Received> received = _channel->receive(_tag, timeout);
      if(!received) {
	return std::nullopt;
      }
      _pending.insert(received->tag);
      return makeDelivery(std::move(received->message), received->deliveryCount,
			  Token{received->tag, received->deliveryCount, received->priority});
    }

    void doAcknowledge(const anch::msg::Delivery& delivery) override {
      const Token& token = std::any_cast<const Token&>(tokenOf(delivery));
      _channel->acknowledge(token.tag);
      _pending.erase(token.tag);
    }

    void doReject(const anch::msg::Delivery& delivery, bool requeue) override {
      const Token& token = std::any_cast<const Token&>(tokenOf(delivery));
      if(requeue) {
	// Published again with its delivery count, then acknowledged (classic queues do not count deliveries)
	_channel->publish("", _queue, delivery.message(), token.priority, std::nullopt, token.deliveryCount);
	_channel->acknowledge(token.tag);
      } else {
	_channel->reject(token.tag, false);
      }
      _pending.erase(token.tag);
    }

    void doClose() override {
      if(!_channel->isOpen()) {
	_pending.clear();
	return;
      }
      _channel->cancel(_tag);
      for(uint64_t tag : _pending) {
	_channel->reject(tag, true);
      }
      _pending.clear();
    }
  };

  /*!
   * RabbitMQ session
   */
  class RabbitMQSession: public anch::msg::Session {
  private:
    /*! Session channel */
    std::shared_ptr<Channel> _channel;

  public:
    /*!
     * \ref RabbitMQSession constructor
     *
     * \param settings the settings
     * \param acknowledge the acknowledgement mode
     * \param transacted \c true for a transacted session
     */
    RabbitMQSession(const Settings& settings, anch::msg::Acknowledge acknowledge, bool transacted):
      anch::msg::Session(acknowledge, transacted, anch::msg::rabbitmq::capabilities()),
      _channel(std::make_shared<Channel>(settings, transacted)) {
      // Nothing to do
    }

    /*!
     * \ref RabbitMQSession destructor
     */
    ~RabbitMQSession() noexcept override {
      close();
    }

  protected:
    void doSend(const anch::msg::Destination& destination, const anch::msg::Message& message,
		const anch::msg::SendOptions& options) override {
      _channel->checkOpen();
      const uint8_t priority = options.priority.value_or(4);
      if(const anch::msg::Queue* queue = std::get_if<anch::msg::Queue>(&destination)) {
	_channel->declareQueue(queue->name);
	_channel->publish("", queue->name, message, priority, options.timeToLive, 0);
      } else {
	const std::string& topic = std::get<anch::msg::Topic>(destination).name;
	_channel->declareExchange(topic);
	_channel->publish(topic, "", message, priority, options.timeToLive, 0);
      }
    }

    std::unique_ptr<anch::msg::Receiver> makeReceiver(const anch::msg::Source& source) override {
      _channel->checkOpen();
      if(const anch::msg::Queue* queue = std::get_if<anch::msg::Queue>(&source)) {
	_channel->declareQueue(queue->name);
	return std::make_unique<RabbitMQReceiver>(_channel, queue->name, false, source, getAcknowledge());
      }
      const anch::msg::Subscription& subscription = std::get<anch::msg::Subscription>(source);
      std::string queue = _channel->declareSubscription(subscription);
      const bool exclusive = !subscription.name.empty() && !subscription.shared;
      return std::make_unique<RabbitMQReceiver>(_channel, std::move(queue), exclusive, source, getAcknowledge());
    }

    void doUnsubscribe(const anch::msg::Subscription& subscription) override {
      _channel->checkOpen();
      _channel->deleteSubscription(subscription);
    }

    void doCommit() override {
      _channel->commit();
    }

    void doRollback() override {
      _channel->rollback();
    }

    void doClose() override {
      _channel->close();
    }
  };

  /*!
   * RabbitMQ connection: settings shared by sessions, which have their own AMQP connections
   */
  class RabbitMQConnection: public anch::msg::Connection {
  private:
    /*! Settings */
    Settings _settings;

  public:
    /*!
     * \ref RabbitMQConnection constructor: checks the broker access
     *
     * \param configuration the configuration
     */
    explicit RabbitMQConnection(const ConnectionConfiguration& configuration):
      anch::msg::Connection(anch::msg::rabbitmq::capabilities()),
      _settings(Settings::of(configuration)) {
      Channel check(_settings, false);
    }

    /*!
     * \ref RabbitMQConnection destructor
     */
    ~RabbitMQConnection() noexcept override {
      close();
    }

  protected:
    std::unique_ptr<anch::msg::Session> makeSession(anch::msg::Acknowledge acknowledge, bool transacted) override {
      return std::make_unique<RabbitMQSession>(_settings, acknowledge, transacted);
    }

    bool checkConnection() const noexcept override {
      return true;
    }

    void doClose() override {
      // Nothing to do: sessions have their own AMQP connections
    }
  };

}


std::shared_ptr<anch::msg::Connection>
anch::msg::rabbitmq::connect(const ConnectionConfiguration& configuration) {
  return std::make_shared<anch::msg::rabbitmq::detail::RabbitMQConnection>(configuration);
}

anch::msg::Capabilities
anch::msg::rabbitmq::capabilities() {
  return anch::msg::Capabilities{
    Capability::QUEUES,
    Capability::TOPICS,
    Capability::DURABLE_SUBSCRIPTIONS,
    Capability::SHARED_SUBSCRIPTIONS,
    Capability::ACKNOWLEDGE,
    Capability::REQUEUE,
    Capability::DEAD_LETTER,
    Capability::DELIVERY_COUNT,
    Capability::PRIORITY,
    Capability::EXPIRATION,
    Capability::PROPERTIES,
    Capability::TRANSACTIONS
  };
}

anch::msg::Connection*
anch_msg_create_connection(const ConnectionConfiguration& configuration) {
  return new anch::msg::rabbitmq::detail::RabbitMQConnection(configuration);
}

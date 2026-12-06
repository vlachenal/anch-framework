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
#include "msg/stomp.hpp"
#include "msg/stompFrame.hpp"

#include "msg/msgException.hpp"
#include "msg/receiver.hpp"
#include "msg/session.hpp"

#include "crypto/tls.hpp"
#include "log/loggerFactory.hpp"
#include "network/ioException.hpp"
#include "network/socket.hpp"
#include "network/tlsSocket.hpp"

#include <algorithm>
#include <atomic>
#include <array>
#include <cctype>
#include <charconv>
#include <chrono>
#include <deque>
#include <map>
#include <set>
#include <string>

using anch::msg::Capability;
using anch::msg::ConnectionConfiguration;
using anch::msg::MsgException;
using anch::msg::stomp::Broker;
using anch::msg::stomp::Frame;

namespace anch::msg::stomp::detail {

  /*! Header: sending instant in nanoseconds */
  constexpr std::string_view TIMESTAMP_HEADER = "x-anch-timestamp";

  /*! Header: ordering key */
  constexpr std::string_view GROUP_KEY_HEADER = "x-anch-group-key";

  /*! Header: reply destination description (\c queue:name or \c topic:name ) */
  constexpr std::string_view REPLY_TO_HEADER = "x-anch-reply-to";

  /*! Header: number of deliveries of a message delivered again by its receiver */
  constexpr std::string_view DELIVERIES_HEADER = "x-anch-deliveries";

  /*! Waiting time of the broker answer to CONNECT */
  constexpr std::chrono::seconds CONNECT_TIMEOUT{10};

  /*! Waiting time of a receipt */
  constexpr std::chrono::seconds RECEIPT_TIMEOUT{30};

  /*!
   * Headers of STOMP and of brokers which are not message properties
   */
  const std::set<std::string, std::less<>> RESERVED_HEADERS = {
    "destination", "subscription", "ack", "id", "message-id", "content-length", "content-type", "content-encoding",
    "receipt", "receipt-id", "transaction", "persistent", "priority", "expires", "expiration", "timestamp",
    "redelivered", "correlation-id", "reply-to", "amqp-message-id", "destination-type", "subscription-type",
    "original-destination", "originalExpiration", "durable", "auto-delete", "exclusive", "x-queue-name",
    "x-max-priority", "x-expires", "x-message-ttl", "x-queue-type", "x-delivery-count", "type", "user-id", "app-id",
    "activemq.subscriptionName", "durable-subscription-name", "client-id", "prefetch-count", "activemq.prefetchSize"
  };

  /*!
   * Prefixes of headers of brokers which are not message properties
   */
  constexpr std::array<std::string_view, 7> RESERVED_PREFIXES = {
    "x-anch-", "x-dead-letter-", "x-death", "x-first-death-", "x-last-death-", "_AMQ_", "JMSX"
  };

  /*!
   * \c true when a header is not a message property
   *
   * \param name the header name
   *
   * \return \c true for STOMP, brokers and AnCH headers
   */
  bool
  reserved(std::string_view name) {
    if(RESERVED_HEADERS.contains(name)) {
      return true;
    }
    return std::ranges::any_of(RESERVED_PREFIXES, [name](std::string_view prefix) { return name.starts_with(prefix); });
  }

  /*!
   * Decode a percent-encoded URL part
   *
   * \param value the encoded value
   *
   * \return the value
   *
   * \throw std::invalid_argument on invalid encoding
   */
  std::string
  percentDecode(std::string_view value) {
    std::string res;
    for(std::size_t i = 0 ; i < value.size() ; ++i) {
      if(value[i] != '%') {
	res += value[i];
	continue;
      }
      unsigned int code = 0;
      if(i + 2 >= value.size()
	 || std::from_chars(value.data() + i + 1, value.data() + i + 3, code, 16).ptr != value.data() + i + 3) {
	throw std::invalid_argument("invalid percent encoding");
      }
      res += static_cast<char>(code);
      i += 2;
    }
    return res;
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
    int64_t res = 0;
    const auto [ptr, error] = std::from_chars(value->data(), value->data() + value->size(), res);
    if(error != std::errc() || ptr != value->data() + value->size() || res < 0 || res > max) {
      throw MsgException("Messaging configuration " + configuration.name + ": invalid " + std::string(key) + " '"
			 + std::string(*value) + "'");
    }
    return res;
  }

  /*!
   * Boolean parameter
   *
   * \param configuration the configuration
   * \param key the parameter key
   * \param defaultValue the default value
   *
   * \return the value
   */
  bool
  boolean(const ConnectionConfiguration& configuration, std::string_view key, bool defaultValue) {
    std::optional<std::string_view> value = configuration.parameter(key);
    if(!value) {
      return defaultValue;
    }
    if(*value != "true" && *value != "false") {
      throw MsgException("Messaging configuration " + configuration.name + ": invalid " + std::string(key) + " '"
			 + std::string(*value) + "'");
    }
    return *value == "true";
  }

  /*!
   * STOMP connection settings
   */
  struct Settings {
    /*! Configuration name */
    std::string name;
    /*! Broker host */
    std::string host;
    /*! Broker port */
    uint16_t port;
    /*! Login */
    std::string login;
    /*! Passcode */
    std::string passcode;
    /*! Virtual host (\c host header) */
    std::string vhost;
    /*! Broker */
    Broker broker;
    /*! Prefetch count */
    int64_t prefetch;
    /*! Wait for sendings receipts */
    bool receipts;
    /*! Persistent messages */
    bool persistent;
    /*! Dead letter queue */
    std::string deadLetterQueue;
    /*! Unused queues expiration */
    std::optional<int64_t> queueExpires;
    /*! Client identifiers prefix */
    std::string clientId;
    /*! TLS context (\c stomp+ssl:// ), \c nullptr without TLS */
    std::shared_ptr<const anch::crypto::TlsContext> tls;
    /*! RabbitMQ dead letter queue declaration status, shared by the connection sessions */
    std::shared_ptr<std::atomic<bool>> deadLetterDeclared = std::make_shared<std::atomic<bool>>(false);

    /*!
     * Read settings
     *
     * \param configuration the connection configuration
     *
     * \return the settings
     */
    static Settings of(const ConnectionConfiguration& configuration) {
      Settings settings;
      settings.name = configuration.name;
      const std::string url(configuration.parameter("url").value_or("stomp://guest:guest@localhost:61613/"));
      const auto invalid = [&configuration, &url](std::string_view why) {
	return MsgException("Messaging configuration " + configuration.name + ": invalid URL " + url + " ("
			    + std::string(why) + ')');
      };
      std::string_view rest;
      bool secure = false;
      for(std::string_view scheme : {"stomp://", "stomp+ssl://", "stomps://"}) {
	if(url.starts_with(scheme)) {
	  rest = std::string_view(url).substr(scheme.size());
	  secure = (scheme != "stomp://");
	  break;
	}
      }
      if(rest.data() == NULL) {
	throw invalid("stomp:// or stomp+ssl:// expected");
      }
      const std::size_t slash = rest.find('/');
      std::string_view authority = rest.substr(0, slash);
      std::string_view path = (slash == std::string_view::npos) ? std::string_view() : rest.substr(slash + 1);
      try {
	const std::size_t at = authority.rfind('@');
	if(at != std::string_view::npos) {
	  std::string_view user = authority.substr(0, at);
	  const std::size_t colon = user.find(':');
	  settings.login = percentDecode(user.substr(0, colon));
	  settings.passcode = (colon == std::string_view::npos) ? std::string() : percentDecode(user.substr(colon + 1));
	  authority = authority.substr(at + 1);
	}
	const std::size_t colon = authority.rfind(':');
	settings.host = std::string(authority.substr(0, colon));
	settings.port = secure ? 61614 : 61613;
	if(colon != std::string_view::npos) {
	  std::string_view port = authority.substr(colon + 1);
	  const auto [ptr, error] = std::from_chars(port.data(), port.data() + port.size(), settings.port);
	  if(error != std::errc() || ptr != port.data() + port.size() || settings.port == 0) {
	    throw invalid("port");
	  }
	}
	settings.vhost = percentDecode(path);
      } catch(const std::invalid_argument& error) {
	throw invalid(error.what());
      }
      if(settings.host.empty()) {
	throw invalid("host");
      }
      settings.broker = anch::msg::stomp::brokerOf(configuration.parameter("broker").value_or("rabbitmq"));
      if(settings.vhost.empty()) {
	settings.vhost = (settings.broker == Broker::RABBITMQ) ? "/" : settings.host;
      }
      settings.prefetch = integer(configuration, "prefetch", 10, 65535);
      settings.receipts = boolean(configuration, "receipts", true);
      settings.persistent = boolean(configuration, "persistent", true);
      std::string_view dlq;
      switch(settings.broker) {
      case Broker::ACTIVEMQ:
	dlq = "ActiveMQ.DLQ";
	break;
      case Broker::ARTEMIS:
	dlq = "DLQ";
	break;
      default:
	dlq = "anch.msg.dead-letter";
      }
      settings.deadLetterQueue = configuration.parameter("dead-letter-queue").value_or(dlq);
      if(configuration.parameter("queue-expires")) {
	settings.queueExpires = integer(configuration, "queue-expires", 0, INT32_MAX);
      }
      settings.clientId = configuration.parameter("client-id").value_or("anch");
      settings.tls = tlsContext(configuration, secure);
      return settings;
    }

    /*!
     * TLS context of a stomp+ssl:// URL (parameters tls-ca, tls-cert, tls-key, tls-key-password, tls-verify)
     *
     * \param configuration the connection configuration
     * \param secure \c true for a TLS URL
     *
     * \return the context, \c nullptr without TLS
     */
    static std::shared_ptr<const anch::crypto::TlsContext> tlsContext(const ConnectionConfiguration& configuration,
								       bool secure) {
      const auto error = [&configuration](const std::string& message) {
	return MsgException("Messaging configuration " + configuration.name + ": " + message);
      };
      if(!secure) {
	for(const auto& [key, value] : configuration.parameters) {
	  if(key.starts_with("tls-")) {
	    throw error(key + " needs a stomp+ssl URL");
	  }
	}
	return nullptr;
      }
      anch::crypto::TlsOptions options;
      options.ca = configuration.parameter("tls-ca").value_or("");
      options.certificate = configuration.parameter("tls-cert").value_or("");
      options.key = configuration.parameter("tls-key").value_or("");
      if(std::optional<std::string_view> password = configuration.parameter("tls-key-password")) {
	options.keyPassword = std::string(*password);
      }
      options.verify = boolean(configuration, "tls-verify", true);
      if(options.certificate.empty() != options.key.empty()) {
	throw error("tls-cert and tls-key go together");
      }
      if(options.keyPassword && options.key.empty()) {
	throw error("tls-key-password needs tls-key");
      }
      if(!options.verify) {
	anch::log::LoggerFactory::getLogger("anch::msg::stomp")
	  .warn("Messaging configuration ", configuration.name, ": broker certificate is not checked (tls-verify=false)");
      }
      try {
	return anch::crypto::TlsContext::client(options);
      } catch(const anch::crypto::TlsException& tlsError) {
	throw error(std::string("invalid TLS configuration: ") + tlsError.what());
      }
    }
  };

  /*!
   * Where frames are sent: STOMP destination and its headers
   */
  struct Target {
    /*! Destination */
    std::string destination;
    /*! Headers of the destination (queue declaration, Artemis routing type) */
    std::vector<std::pair<std::string, std::string>> headers;
  };

  /*!
   * One STOMP connection
   */
  class Link {
  private:
    /*! Settings */
    std::shared_ptr<const Settings> _settings;
    /*! Socket (without TLS) */
    anch::network::Socket _socket;
    /*! TLS connection (stomp+ssl://) */
    anch::network::TlsSocket _tls;
    /*! Frames parser */
    anch::msg::stomp::FrameParser _parser;
    /*! \c true while the connection is usable */
    bool _open;
    /*! Last receipt identifier */
    uint64_t _receipt;
    /*! Last subscription identifier */
    uint64_t _subscription;
    /*! Received messages, by subscription */
    std::map<std::string, std::deque<Frame>, std::less<>> _buffers;

  public:
    /*!
     * \ref Link constructor: connects to the broker
     *
     * \param settings the settings
     * \param clientId the client identifier (durable subscriptions)
     */
    Link(std::shared_ptr<const Settings> settings, const std::optional<std::string>& clientId):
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

    /*!
     * \ref Link destructor
     */
    ~Link() noexcept {
      close();
    }

    /*!
     * Open status getter
     *
     * \return \c true while the connection is usable
     */
    bool isOpen() const noexcept {
      return _open;
    }

    /*!
     * Check that the connection is usable
     */
    void checkOpen() const {
      if(!_open) {
	throw MsgException("STOMP session is not usable anymore", true);
      }
    }

    /*!
     * Close the connection
     */
    void close() noexcept {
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

    /*!
     * New subscription identifier
     *
     * \return the identifier
     */
    std::string nextSubscription() {
      return "sub-" + std::to_string(++_subscription);
    }

    /*!
     * Queue target
     *
     * \param name the queue name
     * \param subscribe \c true for a SUBSCRIBE frame
     *
     * \return the target
     */
    Target queue(std::string_view name, bool subscribe) {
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

    /*!
     * Topic target
     *
     * \param name the topic name
     * \param subscribe \c true for a SUBSCRIBE frame
     *
     * \return the target
     */
    Target topic(std::string_view name, bool subscribe) {
      Target target;
      if(_settings->broker == Broker::ARTEMIS) {
	target.destination = std::string(name);
	target.headers.emplace_back(subscribe ? "subscription-type" : "destination-type", "MULTICAST");
      } else {
	target.destination = "/topic/" + std::string(name);
      }
      return target;
    }

    /*!
     * RabbitMQ queue arguments (priorities, dead letter queue, expiration)
     *
     * \param name the queue name (empty for subscription queues)
     *
     * \return the headers
     */
    std::vector<std::pair<std::string, std::string>> queueArguments(std::string_view name) const {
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

    /*!
     * Declare the RabbitMQ dead letter queue (RabbitMQ drops dead letters of a missing queue) once by connection: the
     * plugin creates a queue at its first sending or subscription. The subscription is made by a temporary
     * connection: a message of the queue delivered meanwhile is given back when it is closed.
     */
    void declareDeadLetterQueue() {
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

    /*!
     * Send a frame
     *
     * \param frame the frame
     */
    void write(const Frame& frame) {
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

    /*!
     * Send a frame and wait for its receipt (messages received meanwhile are buffered)
     *
     * \param frame the frame
     */
    void request(Frame& frame) {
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

    /*!
     * Receive a message of a subscription: messages of other subscriptions are buffered
     *
     * \param subscription the subscription identifier
     * \param timeout the maximum waiting time
     *
     * \return the message frame, if any
     */
    std::optional<Frame> receive(const std::string& subscription, std::chrono::milliseconds timeout) {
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

    /*!
     * Deliver a frame again to its subscription, after the buffered ones
     *
     * \param subscription the subscription identifier
     * \param frame the message frame
     */
    void requeue(const std::string& subscription, Frame frame) {
      _buffers[subscription].push_back(std::move(frame));
    }

    /*!
     * Start buffering the messages of a subscription
     *
     * \param subscription the subscription identifier
     */
    void listen(const std::string& subscription) {
      _buffers[subscription];
    }

    /*!
     * Stop buffering the messages of a subscription: buffered messages are dropped (they are not acknowledged:
     * the broker delivers them again)
     *
     * \param subscription the subscription identifier
     */
    void forget(const std::string& subscription) {
      _buffers.erase(subscription);
    }

  private:
    /*!
     * New receipt identifier
     *
     * \return the identifier
     */
    std::string nextReceipt() {
      return "receipt-" + std::to_string(++_receipt);
    }

    /*!
     * Keep a received frame
     *
     * \param frame the frame
     */
    void buffer(Frame&& frame) {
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

    /*!
     * Mark the connection as unusable and raise a fatal error
     *
     * \param message the error message
     */
    [[noreturn]] void fail(const std::string& message) {
      _open = false;
      _tls.close();
      _socket.close();
      throw MsgException(message, true);
    }

    /*!
     * Read the next frame
     *
     * \param deadline the maximum waiting instant
     *
     * \return the frame, or nothing when the deadline is reached
     *
     * \throw anch::msg::MsgException (fatal) on error or on \c ERROR frame
     */
    std::optional<Frame> read(std::chrono::steady_clock::time_point deadline) {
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
  };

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

  /*!
   * Delivery count from a counter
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

  /*!
   * SEND frame of a message
   *
   * \param settings the settings
   * \param target the destination
   * \param message the message
   * \param options the sending options
   *
   * \return the frame
   *
   * \throw anch::msg::MsgException when a property name is reserved
   */
  Frame
  sendFrame(const Settings& settings, const Target& target, const anch::msg::Message& message,
	    const anch::msg::SendOptions& options) {
    Frame frame{"SEND", target.headers, message.getBody()};
    frame.add("destination", target.destination);
    frame.add("content-type", message.getContentType().toString());
    if(settings.persistent) {
      frame.add("persistent", "true");
    }
    if(options.priority) {
      frame.add("priority", std::to_string(*options.priority));
    } else if(settings.broker == Broker::RABBITMQ || settings.broker == Broker::ARTEMIS) {
      frame.add("priority", "4");  // A message without priority has the lowest one in RabbitMQ priority queues
    }
    if(options.timeToLive) {
      if(settings.broker == Broker::RABBITMQ) {
	frame.add("expiration", std::to_string(options.timeToLive->count()));
      } else {
	const auto expires = std::chrono::duration_cast<std::chrono::milliseconds>(
	  std::chrono::system_clock::now().time_since_epoch()) + *options.timeToLive;
	frame.add("expires", std::to_string(expires.count()));
      }
    }
    frame.add("amqp-message-id", std::string(message.getId()));
    const auto time = static_cast<std::chrono::system_clock::time_point>(message.getTimestamp());
    frame.add(TIMESTAMP_HEADER,
	      std::to_string(std::chrono::duration_cast<std::chrono::nanoseconds>(time.time_since_epoch()).count()));
    if(message.getCorrelationId()) {
      frame.add("correlation-id", *message.getCorrelationId());
    }
    if(message.getReplyTo()) {
      // STOMP destination for other clients (brokers check it), AnCH description for AnCH clients
      const anch::msg::Destination& replyTo = *message.getReplyTo();
      if(const anch::msg::Queue* queue = std::get_if<anch::msg::Queue>(&replyTo)) {
	frame.add("reply-to", settings.broker == Broker::ARTEMIS ? queue->name : "/queue/" + queue->name);
      } else {
	const std::string& topic = std::get<anch::msg::Topic>(replyTo).name;
	frame.add("reply-to", settings.broker == Broker::ARTEMIS ? topic : "/topic/" + topic);
      }
      frame.add(REPLY_TO_HEADER, anch::msg::toString(replyTo));
    }
    if(message.getGroupKey()) {
      frame.add(GROUP_KEY_HEADER, *message.getGroupKey());
    }
    for(const auto& [name, value] : message.getProperties()) {
      if(reserved(name)) {
	throw MsgException("Message property name '" + name + "' is reserved by STOMP or by brokers");
      }
      frame.add(name, value);
    }
    return frame;
  }

  /*!
   * STOMP receiver
   */
  class StompReceiver: public anch::msg::Receiver {
  private:
    /*! Settings */
    std::shared_ptr<const Settings> _settings;
    /*! Connection of the receiver (the session one, or its own one) */
    std::shared_ptr<Link> _link;
    /*! Current transaction of the session (shared, null with its own connection) */
    std::shared_ptr<const std::string> _transaction;
    /*! Subscription identifier */
    std::string _id;
    /*! \c true when the connection is the receiver one */
    bool _own;

  public:
    /*!
     * \ref StompReceiver constructor: subscribes
     *
     * \param settings the settings
     * \param link the connection
     * \param own \c true when the connection is the receiver one
     * \param transaction the transaction of the session
     * \param subscribe the SUBSCRIBE frame (without id)
     * \param source the source
     * \param acknowledge the acknowledgement mode
     */
    StompReceiver(std::shared_ptr<const Settings> settings, std::shared_ptr<Link> link, bool own,
		  std::shared_ptr<const std::string> transaction, Frame subscribe, const anch::msg::Source& source, anch::msg::Acknowledge acknowledge):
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

    /*!
     * \ref StompReceiver destructor
     */
    ~StompReceiver() noexcept override {
      try {
	close();
      } catch(...) {
	// Connection lost: the broker delivers the messages again
      }
    }

  protected:
    std::optional<anch::msg::Delivery> doReceive(std::chrono::milliseconds timeout) override {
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

    void doAcknowledge(const anch::msg::Delivery& delivery) override {
      const Token& token = std::any_cast<const Token&>(tokenOf(delivery));
      Frame ack{"ACK", {}, {}};
      ack.add("id", token.ack);
      transacted(ack);
      _link->write(ack);
    }

    void doReject(const anch::msg::Delivery& delivery, bool requeue) override {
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

    void doClose() override {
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

  private:
    /*!
     * Add the session transaction to a frame
     *
     * \param frame the frame
     */
    void transacted(Frame& frame) const {
      if(!_own && _transaction && !_transaction->empty()) {
	frame.add("transaction", *_transaction);
      }
    }
  };

  /*!
   * STOMP session
   */
  class StompSession: public anch::msg::Session {
  private:
    /*! Settings */
    std::shared_ptr<const Settings> _settings;
    /*! Session connection */
    std::shared_ptr<Link> _link;
    /*! Current transaction (transacted sessions), shared with receivers */
    std::shared_ptr<std::string> _transaction;
    /*! Number of transactions */
    uint64_t _transactions;

  public:
    /*!
     * \ref StompSession constructor
     *
     * \param settings the settings
     * \param acknowledge the acknowledgement mode
     * \param transacted \c true for a transacted session
     */
    StompSession(std::shared_ptr<const Settings> settings, anch::msg::Acknowledge acknowledge, bool transacted):
      anch::msg::Session(acknowledge, transacted, anch::msg::stomp::capabilities(settings->broker)),
      _settings(settings),
      _link(std::make_shared<Link>(settings, std::nullopt)),
      _transaction(std::make_shared<std::string>()),
      _transactions(0) {
      if(transacted) {
	begin();
      }
    }

    /*!
     * \ref StompSession destructor
     */
    ~StompSession() noexcept override {
      close();
    }

  protected:
    void doSend(const anch::msg::Destination& destination, const anch::msg::Message& message,
		const anch::msg::SendOptions& options) override {
      _link->checkOpen();
      Target target;
      if(const anch::msg::Queue* q = std::get_if<anch::msg::Queue>(&destination)) {
	_link->declareDeadLetterQueue();
	target = _link->queue(q->name, false);
      } else {
	target = _link->topic(std::get<anch::msg::Topic>(destination).name, false);
      }
      Frame frame = sendFrame(*_settings, target, message, options);
      if(!_transaction->empty()) {
	frame.add("transaction", *_transaction);
      }
      // Sendings of a transaction are confirmed by the receipt of COMMIT (RabbitMQ sends their receipts then)
      if(_settings->receipts && _transaction->empty()) {
	_link->request(frame);
      } else {
	_link->write(frame);
      }
    }

    std::unique_ptr<anch::msg::Receiver> makeReceiver(const anch::msg::Source& source) override {
      _link->checkOpen();
      const anch::msg::Subscription* subscription = std::get_if<anch::msg::Subscription>(&source);
      std::shared_ptr<Link> link = _link;
      if(subscription != nullptr && !subscription->name.empty() && !rabbitmq()) {
	// ActiveMQ and Artemis durable subscriptions: own connection with the subscription client identifier
	link = std::make_shared<Link>(_settings, clientId(*subscription));
      } else if(rabbitmq() && !isTransacted()) {
	// RabbitMQ keeps the messages delivered to a closed subscription until its connection is closed
	link = std::make_shared<Link>(_settings, std::nullopt);
      }
      const bool own = (link != _link);
      Target target;
      if(const anch::msg::Queue* queue = std::get_if<anch::msg::Queue>(&source)) {
	link->declareDeadLetterQueue();
	target = link->queue(queue->name, true);
      } else {
	link->declareDeadLetterQueue();
	target = link->topic(subscription->topic.name, true);
      }
      Frame subscribe{"SUBSCRIBE", target.headers, {}};
      subscribe.add("destination", target.destination);
      if(subscription != nullptr) {
	for(const auto& [name, value] : durableHeaders(*subscription)) {
	  subscribe.add(name, value);
	}
      }
      auto receiver = std::make_unique<StompReceiver>(_settings, link, own, own ? nullptr : _transaction,
						      std::move(subscribe), source, getAcknowledge());
      return receiver;
    }

    void doUnsubscribe(const anch::msg::Subscription& subscription) override {
      _link->checkOpen();
      if(_settings->broker == Broker::RABBITMQ) {
	// The plugin deletes a durable subscription queue on UNSUBSCRIBE with the subscription headers
	_link->declareDeadLetterQueue();
	Target target = _link->topic(subscription.topic.name, true);
	const std::string id = _link->nextSubscription();
	Frame subscribe{"SUBSCRIBE", target.headers, {}};
	subscribe.add("destination", target.destination).add("id", id).add("ack", "client-individual")
	  .add("prefetch-count", "1");
	std::vector<std::pair<std::string, std::string>> durable = durableHeaders(subscription);
	for(const auto& [name, value] : durable) {
	  subscribe.add(name, value);
	}
	_link->listen(id);
	_link->request(subscribe);
	Frame unsubscribe{"UNSUBSCRIBE", {}, {}};
	unsubscribe.add("id", id);
	for(const auto& [name, value] : durable) {
	  if(name == "durable" || name == "auto-delete" || name == "x-queue-name") {
	    unsubscribe.add(name, value);
	  }
	}
	_link->request(unsubscribe);
	_link->forget(id);
	return;
      }
      // ActiveMQ and Artemis: connection with the subscription client identifier
      Link link(_settings, clientId(subscription));
      Frame unsubscribe{"UNSUBSCRIBE", {}, {}};
      unsubscribe.add("id", "unsubscribe");
      for(const auto& [name, value] : durableHeaders(subscription)) {
	unsubscribe.add(name, value);
      }
      link.request(unsubscribe);
    }

    void doCommit() override {
      end("COMMIT");
      begin();
    }

    void doRollback() override {
      end("ABORT");
      begin();
    }

    void doClose() override {
      if(!_transaction->empty() && _link->isOpen()) {
	try {
	  end("ABORT");
	} catch(...) {
	  // Connection is closed anyway
	}
      }
      _link->close();
    }

  private:
    /*!
     * RabbitMQ status
     *
     * \return \c true for RabbitMQ
     */
    bool rabbitmq() const noexcept {
      return _settings->broker == Broker::RABBITMQ;
    }

    /*!
     * Client identifier of a durable subscription (ActiveMQ, Artemis)
     *
     * \param subscription the subscription
     *
     * \return the client identifier
     */
    std::string clientId(const anch::msg::Subscription& subscription) const {
      return _settings->clientId + '.' + subscription.topic.name + '.' + subscription.name;
    }

    /*!
     * Headers of a named subscription
     *
     * \param subscription the subscription
     *
     * \return the headers
     */
    std::vector<std::pair<std::string, std::string>> durableHeaders(const anch::msg::Subscription& subscription) const {
      std::vector<std::pair<std::string, std::string>> headers;
      switch(_settings->broker) {
      case Broker::RABBITMQ:
	headers = _link->queueArguments("");
	if(!subscription.name.empty()) {
	  headers.emplace_back("durable", "true");
	  headers.emplace_back("auto-delete", "false");
	  headers.emplace_back("x-queue-name", subscription.topic.name + '.' + subscription.name);
	}
	break;
      case Broker::ACTIVEMQ:
	if(!subscription.name.empty()) {
	  headers.emplace_back("activemq.subscriptionName", subscription.name);
	}
	break;
      case Broker::ARTEMIS:
	if(!subscription.name.empty()) {
	  headers.emplace_back("durable-subscription-name", subscription.name);
	}
	break;
      default:
	break;
      }
      return headers;
    }

    /*!
     * Begin a transaction
     */
    void begin() {
      *_transaction = "tx-" + std::to_string(++_transactions);
      Frame frame{"BEGIN", {}, {}};
      frame.add("transaction", *_transaction);
      _link->write(frame);
    }

    /*!
     * End the current transaction
     *
     * \param command \c COMMIT or \c ABORT
     */
    void end(const std::string& command) {
      Frame frame{command, {}, {}};
      frame.add("transaction", *_transaction);
      _transaction->clear();
      _link->request(frame);
    }
  };

  /*!
   * STOMP connection: settings shared by sessions, which have their own STOMP connections
   */
  class StompConnection: public anch::msg::Connection {
  private:
    /*! Settings, shared with sessions */
    std::shared_ptr<const Settings> _settings;

  public:
    /*!
     * \ref StompConnection constructor: checks the broker access
     *
     * \param settings the settings
     */
    explicit StompConnection(Settings settings):
      anch::msg::Connection(anch::msg::stomp::capabilities(settings.broker)),
      _settings(std::make_shared<const Settings>(std::move(settings))) {
      Link check(_settings, std::nullopt);
    }

    /*!
     * \ref StompConnection destructor
     */
    ~StompConnection() noexcept override {
      close();
    }

  protected:
    std::unique_ptr<anch::msg::Session> makeSession(anch::msg::Acknowledge acknowledge, bool transacted) override {
      return std::make_unique<StompSession>(_settings, acknowledge, transacted);
    }

    bool checkConnection() const noexcept override {
      return true;
    }

    void doClose() override {
      // Nothing to do: sessions have their own STOMP connections
    }
  };

}

Broker
anch::msg::stomp::brokerOf(std::string_view name) {
  std::string lower(name);
  std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  if(lower == "rabbitmq") {
    return Broker::RABBITMQ;
  }
  if(lower == "activemq") {
    return Broker::ACTIVEMQ;
  }
  if(lower == "artemis") {
    return Broker::ARTEMIS;
  }
  if(lower == "generic") {
    return Broker::GENERIC;
  }
  throw MsgException("Unknown STOMP broker '" + std::string(name) + "' (rabbitmq, activemq, artemis or generic)");
}

std::shared_ptr<anch::msg::Connection>
anch::msg::stomp::connect(const ConnectionConfiguration& configuration) {
  return std::make_shared<anch::msg::stomp::detail::StompConnection>(
    anch::msg::stomp::detail::Settings::of(configuration));
}

anch::msg::Capabilities
anch::msg::stomp::capabilities(Broker broker) {
  anch::msg::Capabilities caps{
    Capability::QUEUES,
    Capability::TOPICS,
    Capability::ACKNOWLEDGE,
    Capability::REQUEUE,
    Capability::DEAD_LETTER,
    Capability::DELIVERY_COUNT,
    Capability::EXPIRATION,
    Capability::PROPERTIES,
    Capability::TRANSACTIONS
  };
  switch(broker) {
  case Broker::RABBITMQ:
  case Broker::ARTEMIS:
    caps.add(Capability::DURABLE_SUBSCRIPTIONS);
    caps.add(Capability::SHARED_SUBSCRIPTIONS);
    caps.add(Capability::PRIORITY);
    break;
  case Broker::ACTIVEMQ:
    caps.add(Capability::DURABLE_SUBSCRIPTIONS);
    break;
  case Broker::GENERIC:
    caps.remove(Capability::EXPIRATION);
    break;
  }
  return caps;
}

anch::msg::Connection*
anch_msg_create_connection(const ConnectionConfiguration& configuration) {
  return new anch::msg::stomp::detail::StompConnection(anch::msg::stomp::detail::Settings::of(configuration));
}

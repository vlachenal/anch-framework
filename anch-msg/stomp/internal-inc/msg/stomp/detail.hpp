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

#pragma once

#include "msg/stomp.hpp"
#include "msg/detail/stompFrame.hpp"

#include "msg/driver.hpp"
#include "msg/msgException.hpp"
#include "msg/receiver.hpp"
#include "msg/session.hpp"

#include "crypto/tls.hpp"
#include "log/loggerFactory.hpp"
#include "network/ioException.hpp"
#include "network/socket.hpp"
#include "network/tlsParameters.hpp"
#include "network/tlsSocket.hpp"
#include "stringUtils.hpp"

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

  using anch::msg::driver::DELIVERIES_HEADER;
  using anch::msg::driver::GROUP_KEY_HEADER;
  using anch::msg::driver::REPLY_TO_HEADER;
  using anch::msg::driver::TIMESTAMP_HEADER;

  /*! Waiting time of the broker answer to CONNECT */
  constexpr std::chrono::seconds CONNECT_TIMEOUT{10};

  /*! Waiting time of a receipt */
  constexpr std::chrono::seconds RECEIPT_TIMEOUT{30};

  /*!
   * \c true when a header is not a message property
   *
   * \param name the header name
   *
   * \return \c true for STOMP, brokers and AnCH headers
   */
  bool
  reserved(std::string_view name);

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
  urlDecode(std::string_view value);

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
    static Settings of(const ConnectionConfiguration& configuration);

    /*!
     * TLS context of a stomp+ssl:// URL (parameters tls-ca, tls-cert, tls-key, tls-key-password, tls-verify)
     *
     * \param configuration the connection configuration
     * \param secure \c true for a TLS URL
     *
     * \return the context, \c nullptr without TLS
     */
    static std::shared_ptr<const anch::crypto::TlsContext> tlsContext(const ConnectionConfiguration& configuration,
								       bool secure);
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
    Link(std::shared_ptr<const Settings> settings, const std::optional<std::string>& clientId);

    /*!
     * \ref Link destructor
     */
    ~Link() noexcept;

    /*!
     * Open status getter
     *
     * \return \c true while the connection is usable
     */
    bool isOpen() const noexcept;

    /*!
     * Check that the connection is usable
     */
    void checkOpen() const;

    /*!
     * Close the connection
     */
    void close() noexcept;

    /*!
     * New subscription identifier
     *
     * \return the identifier
     */
    std::string nextSubscription();

    /*!
     * Queue target
     *
     * \param name the queue name
     * \param subscribe \c true for a SUBSCRIBE frame
     *
     * \return the target
     */
    Target queue(std::string_view name, bool subscribe);

    /*!
     * Topic target
     *
     * \param name the topic name
     * \param subscribe \c true for a SUBSCRIBE frame
     *
     * \return the target
     */
    Target topic(std::string_view name, bool subscribe);

    /*!
     * RabbitMQ queue arguments (priorities, dead letter queue, expiration)
     *
     * \param name the queue name (empty for subscription queues)
     *
     * \return the headers
     */
    std::vector<std::pair<std::string, std::string>> queueArguments(std::string_view name) const;

    /*!
     * Declare the RabbitMQ dead letter queue (RabbitMQ drops dead letters of a missing queue) once by connection: the
     * plugin creates a queue at its first sending or subscription. The subscription is made by a temporary
     * connection: a message of the queue delivered meanwhile is given back when it is closed.
     */
    void declareDeadLetterQueue();

    /*!
     * Send a frame
     *
     * \param frame the frame
     */
    void write(const Frame& frame);

    /*!
     * Send a frame and wait for its receipt (messages received meanwhile are buffered)
     *
     * \param frame the frame
     */
    void request(Frame& frame);

    /*!
     * Receive a message of a subscription: messages of other subscriptions are buffered
     *
     * \param subscription the subscription identifier
     * \param timeout the maximum waiting time
     *
     * \return the message frame, if any
     */
    std::optional<Frame> receive(const std::string& subscription, std::chrono::milliseconds timeout);

    /*!
     * Deliver a frame again to its subscription, after the buffered ones
     *
     * \param subscription the subscription identifier
     * \param frame the message frame
     */
    void requeue(const std::string& subscription, Frame frame);

    /*!
     * Start buffering the messages of a subscription
     *
     * \param subscription the subscription identifier
     */
    void listen(const std::string& subscription);

    /*!
     * Stop buffering the messages of a subscription: buffered messages are dropped (they are not acknowledged:
     * the broker delivers them again)
     *
     * \param subscription the subscription identifier
     */
    void forget(const std::string& subscription);

  private:
    /*!
     * New receipt identifier
     *
     * \return the identifier
     */
    std::string nextReceipt();

    /*!
     * Keep a received frame
     *
     * \param frame the frame
     */
    void buffer(Frame&& frame);

    /*!
     * Mark the connection as unusable and raise a fatal error
     *
     * \param message the error message
     */
    [[noreturn]] void fail(const std::string& message);

    /*!
     * Read the next frame
     *
     * \param deadline the maximum waiting instant
     *
     * \return the frame, or nothing when the deadline is reached
     *
     * \throw anch::msg::MsgException (fatal) on error or on \c ERROR frame
     */
    std::optional<Frame> read(std::chrono::steady_clock::time_point deadline);
  };

  /*!
   * Delivery count from a counter
   *
   * \param value the value
   *
   * \return the value, bounded
   */
  uint32_t
  count(int64_t value);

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
	    const anch::msg::SendOptions& options);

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
		  std::shared_ptr<const std::string> transaction, Frame subscribe, const anch::msg::Source& source,
		  anch::msg::Acknowledge acknowledge);

    /*!
     * \ref StompReceiver destructor
     */
    ~StompReceiver() noexcept override;

  protected:
    std::optional<anch::msg::Delivery> doReceive(std::chrono::milliseconds timeout) override;

    void doAcknowledge(const anch::msg::Delivery& delivery) override;

    void doReject(const anch::msg::Delivery& delivery, bool requeue) override;

    void doClose() override;

  private:
    /*!
     * Add the session transaction to a frame
     *
     * \param frame the frame
     */
    void transacted(Frame& frame) const;
  };

}

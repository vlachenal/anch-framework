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

#include "msg/rabbitmq.hpp"

#include "msg/driver.hpp"
#include "msg/msgException.hpp"
#include "msg/receiver.hpp"
#include "msg/session.hpp"

#include <rabbitmq-c/amqp.h>
#include <rabbitmq-c/framing.h>
#include <rabbitmq-c/ssl_socket.h>
#include <rabbitmq-c/tcp_socket.h>

#include "log/loggerFactory.hpp"
#include "network/tlsParameters.hpp"

#include <chrono>
#include <deque>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
#include <sys/time.h>

using anch::msg::Capability;
using anch::msg::ConnectionConfiguration;
using anch::msg::MsgException;

namespace anch::msg::rabbitmq::detail {

  using anch::msg::driver::DELIVERIES_HEADER;
  using anch::msg::driver::GROUP_KEY_HEADER;
  using anch::msg::driver::RESERVED_PREFIX;
  using anch::msg::driver::TIMESTAMP_HEADER;

  /*! The only channel of each AMQP connection */
  constexpr amqp_channel_t CHANNEL = 1;

  /*! Header: delivery count of quorum queues */
  inline const std::string DELIVERY_COUNT_HEADER("x-delivery-count");

  /*!
   * AMQP bytes of a string (not copied)
   *
   * \param value the string
   *
   * \return the bytes
   */
  amqp_bytes_t
  bytes(std::string_view value);

  /*!
   * String of AMQP bytes
   *
   * \param value the bytes
   *
   * \return the string
   */
  std::string
  str(amqp_bytes_t value);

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
    /*! TLS options: trusted authorities, client certificate (mutual authentication), verification of the broker
     *  certificate and host name (applied by librabbitmq-c) */
    anch::crypto::TlsOptions tlsOptions;

    /*!
     * Read settings
     *
     * \param configuration the connection configuration
     *
     * \return the settings
     */
    static Settings of(const ConnectionConfiguration& configuration);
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
   * Delivery count from a 32 bits counter
   *
   * \param value the value
   *
   * \return the value, bounded
   */
  uint32_t
  count(int64_t value);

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
    Channel(const Settings& settings, bool transacted);

    /*!
     * Create and configure a TLS socket
     *
     * \return the socket
     *
     * \throw anch::msg::MsgException when the certificates can not be loaded
     */
    amqp_socket_t* tlsSocket();

    /*!
     * \ref Channel destructor
     */
    ~Channel() noexcept;

    /*!
     * Close the connection
     */
    void close() noexcept;

    /*!
     * Open status getter
     *
     * \return \c true while the channel is usable
     */
    bool isOpen() const noexcept;

    /*!
     * Settings getter
     *
     * \return the settings
     */
    const Settings& settings() const noexcept;

    /*!
     * Check an RPC reply
     *
     * \param reply the reply
     * \param what the operation
     *
     * \throw anch::msg::MsgException (fatal) when the reply is an error: channel can not be used anymore
     */
    void check(const amqp_rpc_reply_t& reply, std::string_view what);

    /*!
     * Check a status
     *
     * \param status the status
     * \param what the operation
     *
     * \throw anch::msg::MsgException (fatal) when the status is an error
     */
    void checkStatus(int status, std::string_view what);

    /*!
     * Check that the channel is usable
     */
    void checkOpen() const;

    /*!
     * Declare a queue
     *
     * \param name the queue name
     */
    void declareQueue(std::string_view name);

    /*!
     * Declare a topic exchange
     *
     * \param name the topic name
     */
    void declareExchange(std::string_view name);

    /*!
     * Durable subscription queue name
     *
     * \param subscription the subscription
     *
     * \return the queue name
     */
    static std::string subscriptionQueue(const anch::msg::Subscription& subscription);

    /*!
     * Declare the queue of a subscription and bind it to its topic
     *
     * \param subscription the subscription
     *
     * \return the queue name
     */
    std::string declareSubscription(const anch::msg::Subscription& subscription);

    /*!
     * Delete the queue of a durable subscription when it has no consumer
     *
     * \param subscription the subscription
     */
    void deleteSubscription(const anch::msg::Subscription& subscription);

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
		 uint8_t priority, const std::optional<std::chrono::milliseconds>& timeToLive, uint32_t deliveries);

    /*!
     * Start consuming a queue
     *
     * \param queue the queue
     * \param exclusive \c true for the only consumer of the queue
     *
     * \return the consumer tag
     */
    std::string consume(std::string_view queue, bool exclusive);

    /*!
     * Stop consuming: buffered messages are delivered again
     *
     * \param tag the consumer tag
     */
    void cancel(const std::string& tag);

    /*!
     * Acknowledge a message
     *
     * \param tag the delivery tag
     */
    void acknowledge(uint64_t tag);

    /*!
     * Reject a message
     *
     * \param tag the delivery tag
     * \param requeue \c true to deliver it again
     */
    void reject(uint64_t tag, bool requeue);

    /*!
     * Commit the transaction
     */
    void commit();

    /*!
     * Roll back the transaction
     */
    void rollback();

    /*!
     * Receive a message of a consumer: messages of other consumers of the channel are buffered
     *
     * \param tag the consumer tag
     * \param timeout the maximum waiting time
     *
     * \return the message, if any
     */
    std::optional<Received> receive(const std::string& tag, std::chrono::milliseconds timeout);

  private:
    /*!
     * Handle a frame which is not a message delivery
     */
    void handleFrame();

    /*!
     * Decode a delivery
     *
     * \param envelope the delivery
     *
     * \return the received message
     */
    static Received decode(const amqp_envelope_t& envelope);
  };

}

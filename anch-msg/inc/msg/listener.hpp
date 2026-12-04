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

#include "anch-msg-export.hpp"

#include "msg/connection.hpp"
#include "msg/delivery.hpp"
#include "msg/destination.hpp"
#include "msg/message.hpp"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <stop_token>
#include <thread>
#include <vector>

namespace anch::msg {

  /*!
   * \brief Listener options
   *
   * \since 0.3
   */
  struct ListenerOptions {

    /*! Number of threads: each thread has its own session and receiver */
    uint32_t threads = 1;

    /*! Maximum number of deliveries of a message whose handler fails, before it is rejected without new delivery */
    uint32_t maxDeliveries = 5;

    /*! Reception waiting time: maximum delay of \ref Listener::stop */
    std::chrono::milliseconds pollTimeout{500};

    /*! First delay before creating again a session after an error, doubled at each new error */
    std::chrono::milliseconds retryDelay{100};

    /*! Maximum delay before creating again a session after an error */
    std::chrono::milliseconds maxRetryDelay{30000};

  };

  /*!
   * \brief Asynchronous messages processing
   *
   * Each thread of the listener creates a session and a receiver on the source, then gives the received messages to
   * the handler:
   * - when the handler returns, the message is acknowledged ;
   * - when the body is invalid (\ref InvalidBody ), the message is rejected without new delivery (dead letter queue
   *   when the provider has one) ;
   * - when the handler raises another exception, the message is delivered again (capability \c REQUEUE ) until
   *   \ref ListenerOptions::maxDeliveries , then rejected without new delivery.
   *
   * Without capability \c ACKNOWLEDGE , messages are acknowledged at reception, before processing. Errors of the
   * provider close the session, which is created again after a growing delay. Errors are logged by anch-log (logger
   * \c anch::msg::Listener ).
   *
   * The handler is called by several threads when \ref ListenerOptions::threads is greater than 1.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_MSG_EXPORT Listener {

    // Attributes +
  private:
    /*! Connection */
    std::shared_ptr<anch::msg::Connection> _connection;

    /*! Queue or subscription */
    anch::msg::Source _source;

    /*! Messages handler */
    std::function<void(const anch::msg::Message&)> _handler;

    /*! Options */
    anch::msg::ListenerOptions _options;

    /*! Processing threads */
    std::vector<std::jthread> _threads;

    /*! Start / stop mutex */
    std::mutex _mutex;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Listener constructor. Processing starts with \ref start .
     *
     * \param connection the connection
     * \param source the queue or the subscription
     * \param handler the messages handler
     * \param options the options
     *
     * \throw std::invalid_argument when there is no thread or no delivery
     */
    Listener(std::shared_ptr<anch::msg::Connection> connection, anch::msg::Source source,
	     std::function<void(const anch::msg::Message&)> handler, anch::msg::ListenerOptions options = {});

    /*!
     * Prohibits \ref Listener copy constructor
     */
    Listener(const Listener&) = delete;

    /*!
     * Prohibits \ref Listener move constructor
     */
    Listener(Listener&&) = delete;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref Listener destructor: stops processing
     */
    ~Listener() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Start processing (nothing is done when already started)
     */
    void start();

    /*!
     * Stop processing: messages being processed are finished, sessions are closed (at most
     * \ref ListenerOptions::pollTimeout after the call, plus the end of the handlers)
     */
    void stop();

    /*!
     * Running status getter
     *
     * \return \c true when started
     */
    bool isRunning();
    // Methods -

  private:
    /*!
     * Processing thread
     *
     * \param stop the stop token
     */
    void run(std::stop_token stop);

    /*!
     * Process a delivery
     *
     * \param delivery the delivery
     */
    void process(anch::msg::Delivery& delivery);

  };

}

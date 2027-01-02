/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2012 Vincent Lachenal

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

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>

#include "crypto/tls.hpp"
#include "network/socket.hpp"
#include "network/tlsSocket.hpp"

namespace anch::log::detail {

  /*!
   * \brief Configuration of \ref LogstashSender
   */
  struct LogstashSettings {
    /*! Host name or address */
    std::string host;
    /*! Port */
    std::uint16_t port = 0;
    /*! TLS context, \c nullptr without TLS */
    std::shared_ptr<const anch::crypto::TlsContext> tls;
    /*! Maximum size of the queue */
    std::size_t queueSize = 0;
    /*! Connection timeout */
    std::chrono::milliseconds timeout{0};
    /*! Delay between two connection attempts */
    std::chrono::milliseconds retryDelay{0};
    /*! Maximum duration to send the queue on stop */
    std::chrono::milliseconds stopTimeout{0};
    /*! Append the line which gives a number of lost messages */
    std::function<void(std::uint64_t, std::string&)> appendLost;
  };

  /*!
   * \brief Queue of lines sent by a dedicated thread over a TCP or TLS connection
   */
  class LogstashSender {

    // Attributes +
  private:
    /*! Configuration */
    const LogstashSettings _settings;

    /*! Protects the attributes which are declared up to \c _done */
    std::mutex _mutex;

    /*! The sending thread waits for lines, or for the next attempt, on this condition */
    std::condition_variable _wait;

    /*! \ref stop waits for the end of the sending thread on this condition */
    std::condition_variable _finished;

    /*! Lines which the sending thread has not taken */
    std::string _pending;

    /*! Size of the lines which the sending thread has taken */
    std::size_t _taken;

    /*! Number of lines lost since the last ones taken */
    std::uint64_t _lost;

    /*! Descriptor of the opened connection, \c -1 without connection */
    int _descriptor;

    /*! The sender is stopped */
    bool _stop;

    /*! Date after which the remaining lines are given up (when it is stopped) */
    std::chrono::steady_clock::time_point _deadline;

    /*! The sending thread has ended */
    bool _done;

    /*! Lines being sent (sending thread only) */
    std::string _batch;

    /*! Number of bytes of \c _batch which have been sent (sending thread only) */
    std::size_t _offset;

    /*! Connection without TLS (sending thread only) */
    anch::network::Socket _socket;

    /*! Connection with TLS (sending thread only) */
    anch::network::TlsSocket _tls;

    /*! The connection failure has been written on the standard error (sending thread only) */
    bool _reported;

    /*! Sending thread (declared last: it uses the other attributes) */
    std::thread _thread;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref LogstashSender constructor: start the sending thread
     *
     * \param settings the configuration
     */
    explicit LogstashSender(LogstashSettings settings);

    /*! Not copyable */
    LogstashSender(const LogstashSender&) = delete;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref LogstashSender destructor: \ref stop
     */
    ~LogstashSender() noexcept;
    // Destructor -

    // Methods +
  public:
    /*! Not copyable */
    LogstashSender& operator=(const LogstashSender&) = delete;

    /*!
     * Queue a line. It is lost when the queue is full, and ignored when the sender is stopped.
     *
     * \param line the line, with its end of line
     */
    void push(std::string_view line);

    /*!
     * Send the queued lines, during the stop timeout at most, and stop the sending thread. Nothing is done when it is
     * already stopped.
     */
    void stop() noexcept;

  private:
    /*!
     * Sending thread
     */
    void run() noexcept;

    /*!
     * Take the queued lines as the next ones to send
     *
     * \param lock the lock of \c _mutex
     *
     * \return \c false when the sender is stopped and nothing is queued
     */
    bool take(std::unique_lock<std::mutex>& lock);

    /*!
     * Send the lines which have been taken, after having opened the connection when there is none
     *
     * \return \c false on error: the lines which have not been sent are kept
     */
    bool send() noexcept;

    /*!
     * Open the connection
     */
    void open();

    /*!
     * Close the connection
     */
    void close() noexcept;

    /*!
     * End the connection: wait until Logstash has read everything, up to the stop deadline
     */
    void finish() noexcept;

    /*!
     * Check if Logstash has not closed the connection
     *
     * \return \c true when the connection is opened
     */
    bool isAlive() const noexcept;

    /*!
     * Write an error on the standard error, once until the connection is back
     *
     * \param message the message
     */
    void report(std::string_view message) noexcept;
    // Methods -

  };

}  // anch::log::detail

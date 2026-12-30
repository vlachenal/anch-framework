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

// Internal Redis client of the AnCH Redis drivers (anch-msg-redis, anch-cache-redis): not installed, compiled in each
// driver (hidden symbols).

#include "crypto/tls.hpp"
#include "log/logger.hpp"
#include "network/socket.hpp"
#include "network/tlsSocket.hpp"

#include <hiredis/hiredis.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anch::redis {

  /*!
   * Raise a driver exception (it must not return)
   *
   * \param message the error message
   * \param fatal \c true when the connection is not usable anymore
   */
  using Raise = void (*)(const std::string& message, bool fatal);

  /*!
   * \brief Redis server and connection parameters
   */
  struct Endpoint {
    /*! Server host */
    std::string host;
    /*! Server port */
    uint16_t port = 6379;
    /*! User (ACL) */
    std::optional<std::string> user;
    /*! Password */
    std::optional<std::string> password;
    /*! Database */
    int64_t database = 0;
    /*! TLS context (\c rediss:// ), \c nullptr without TLS */
    std::shared_ptr<const anch::crypto::TlsContext> tls;

    /*!
     * Server name
     *
     * \return \c host:port
     */
    std::string name() const;
  };

  /*!
   * Read the server of a configuration: \c url parameter (\c redis://[user:password\@]host:port[/database] or
   * \c rediss:// ) and TLS parameters (\c tls-ca , \c tls-cert , \c tls-key , \c tls-key-password , \c tls-verify )
   *
   * \param context the configuration description in errors (\c "Messaging configuration orders" , ...)
   * \param parameters the configuration parameters
   * \param logger the driver logger (warning of \c tls-verify=false )
   * \param raise the driver exception
   *
   * \return the server
   */
  Endpoint endpointOf(const std::string& context, const std::map<std::string, std::string, std::less<>>& parameters,
		      const anch::log::Logger& logger, Raise raise);

  /*! Command: arguments */
  using Command = std::vector<std::string>;

  /*!
   * \brief hiredis reply deleter
   */
  struct ReplyDeleter {
    /*!
     * Free a reply
     *
     * \param reply the reply
     */
    void operator()(redisReply* reply) const noexcept;
  };

  /*! Command reply */
  using Reply = std::unique_ptr<redisReply, ReplyDeleter>;

  /*!
   * Reply text
   *
   * \param reply the reply
   *
   * \return the text
   */
  std::string_view text(const redisReply* reply);

  /*!
   * \brief hiredis reader deleter
   */
  struct ReaderDeleter {
    /*!
     * Free a reader
     *
     * \param reader the reader
     */
    void operator()(redisReader* reader) const noexcept;
  };

  /*!
   * \brief One Redis connection: TCP or TLS socket of anch-network ; commands formatted and replies parsed by hiredis
   *
   * Connections are confined to a thread. After a connection error, or a timeout in the middle of a reply, the
   * connection is broken: its next commands raise fatal exceptions.
   */
  class Link {
  private:
    /*! Server */
    std::shared_ptr<const Endpoint> _endpoint;
    /*! Driver exception */
    Raise _raise;
    /*! Socket (without TLS) */
    anch::network::Socket _socket;
    /*! TLS connection (rediss://) */
    anch::network::TlsSocket _tls;
    /*! Replies parser */
    std::unique_ptr<redisReader, ReaderDeleter> _reader;
    /*! \c true after a connection error: replies of the server can not be matched with commands anymore */
    bool _broken;

  public:
    /*!
     * \ref Link constructor: connects, authenticates and selects the database
     *
     * \param endpoint the server
     * \param timeout the waiting time of answers (and of sendings)
     * \param raise the driver exception
     */
    Link(std::shared_ptr<const Endpoint> endpoint, std::chrono::milliseconds timeout, Raise raise);

    Link(const Link&) = delete;

    /*!
     * Set the answers waiting time
     *
     * \param delay the delay
     */
    void timeout(std::chrono::milliseconds delay);

    /*!
     * Send a command
     *
     * \param command the command
     *
     * \return the reply, which can be an error
     */
    Reply send(const Command& command);

    /*!
     * Send a command which has to succeed (error replies raise non fatal exceptions)
     *
     * \param command the command
     *
     * \return the reply
     */
    Reply call(const Command& command);

    /*!
     * Send commands at once
     *
     * \param commands the commands
     *
     * \return their replies
     */
    std::vector<Reply> pipeline(const std::vector<Command>& commands);

    /*!
     * Check the connection
     *
     * \return \c true when it can be used
     */
    bool isValid() const;

  private:
    /*!
     * Raise a driver exception
     *
     * \param message the error message
     * \param fatal \c true when the connection is not usable anymore
     */
    [[noreturn]] void raise(const std::string& message, bool fatal) const;

    /*!
     * Format a command (RESP)
     *
     * \param command the command
     *
     * \return the command bytes
     */
    std::string format(const Command& command) const;

    /*!
     * Send bytes
     *
     * \param data the bytes
     */
    void write(const std::string& data);

    /*!
     * Read the next reply
     *
     * \param command the command name (errors)
     *
     * \return the reply
     */
    Reply read(const std::string& command);

    /*!
     * Raise a fatal exception: the connection is not usable anymore
     *
     * \param command the command name
     * \param message the error message
     */
    [[noreturn]] void fail(const std::string& command, const std::string& message);
  };

}  // anch::redis

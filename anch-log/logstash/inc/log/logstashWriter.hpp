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

#include "anch-log-logstash-export.hpp"

#include <memory>

#include "log/writer.hpp"


namespace anch::log {

  namespace detail {
    class LogstashSender;
  }

  /*!
   * \brief Writer which sends messages to Logstash over a TCP or TLS connection (input \c tcp , codec \c json_lines )
   *
   * Messages have the \c logstash format of \ref Writer . They are formatted in the logging thread, queued, and sent
   * by a dedicated thread, whatever the \c low-priority option is: logging never waits for the network.\n
   * The application starts and goes on when Logstash is not available: messages are kept in the queue, and lost when
   * it is full. A message gives the number of lost messages as soon as the connection is back. TCP does not tell which
   * messages have been read: the last ones sent before a failure of Logstash can be lost (behind a TCP proxy, every
   * message that it has accepted while Logstash was not available).\n
   * \n
   * Configuration:
   * - \c host and \c port (both mandatory) ;
   * - \c queue-size : maximum size of the queue, with \c K , \c M , \c G or \c T unit ( \c 8M by default) ;
   * - \c timeout : maximum duration in milliseconds of the connection, and of each step of the TLS handshake (3000 by
   *   default) ;
   * - \c retry-delay : delay in milliseconds between two connection attempts (5000 by default) ;
   * - \c stop-timeout : maximum duration in milliseconds to send the queue when the application stops (2000 by
   *   default). A connection which is being opened is waited for, up to \c timeout ;
   * - \c tls : \c true for a TLS connection ( \c false by default), with the parameters of
   *   \c anch::network::tlsOptions : \c tls-ca , \c tls-cert , \c tls-key , \c tls-key-password , \c tls-verify .
   *
   * It is created by the \c logstash module, which is loaded when it is used. With static libraries, the application
   * has to register it with \ref WriterRegistry::registerWriter .
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  class ANCH_LOG_LOGSTASH_EXPORT LogstashWriter: public Writer {

    // Attributes +
  private:
    /*! Queue and sending thread */
    std::unique_ptr<anch::log::detail::LogstashSender> _sender;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref LogstashWriter constructor: start the sending thread, without waiting for the connection
     *
     * \param conf the writer's configuration
     *
     * \throw std::invalid_argument invalid configuration
     */
    explicit LogstashWriter(const anch::conf::Section& conf);
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref LogstashWriter destructor: send the queued messages (during \c stop-timeout at most)
     */
    virtual ~LogstashWriter();
    // Destructor -

    // Methods +
  public:
    /*!
     * Queue a message
     *
     * \param record the message
     */
    virtual void write(const anch::log::Record& record) override;
    // Methods -

  };

}  // anch::log

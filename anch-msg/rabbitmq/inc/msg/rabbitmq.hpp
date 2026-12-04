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

#include "anch-msg-rabbitmq-export.hpp"

#include "msg/capabilities.hpp"
#include "msg/connection.hpp"
#include "msg/connectionFactory.hpp"

#include <memory>

namespace anch::msg::rabbitmq {

  /*!
   * Connect to a RabbitMQ broker (AMQP 0-9-1, librabbitmq-c)
   *
   * Parameters of the configuration:
   * - \c url : broker URL, \c amqp://guest:guest\@localhost:5672/ by default ; \c amqps:// for TLS (port 5671 by
   *   default) ;
   * - \c prefetch : unacknowledged messages sent in advance to each session, 10 by default ;
   * - \c heartbeat : heartbeat interval in seconds, 0 (disabled) by default ;
   * - \c persistent : \c true (default) to store messages on disk ;
   * - \c dead-letter-queue : queue of rejected messages, \c anch.msg.dead-letter by default ;
   * - \c queue-expires : delay in milliseconds after which an unused queue is deleted (\c x-expires ), none by
   *   default ;
   * - TLS parameters (\c amqps URL only):
   *   - \c tls-ca : trusted authorities file (PEM), system trusted authorities by default ;
   *   - \c tls-cert and \c tls-key : client certificate and key files (PEM), for mutual authentication ;
   *   - \c tls-key-password : client key password ;
   *   - \c tls-verify : \c true (default) to check the broker certificate and host name ; \c false is logged as a
   *     warning.
   *
   * TLS (1.2 at least) is handled by librabbitmq-c (OpenSSL). Authentication uses the user and password of the URL.
   *
   * Each session has its own AMQP connection and channel (librabbitmq-c connections are not thread safe). Queues
   * and exchanges are declared at their first use: durable queues with priorities (0 to 9) and the dead letter
   * queue, fanout exchanges for topics, queues \c \<topic\>.\<subscription\> for durable subscriptions. A message
   * rejected with new delivery is published again at the end of its queue with its delivery count.
   *
   * The connection checks the broker access when it is created.
   *
   * \param configuration the connection configuration
   *
   * \return the connection
   *
   * \throw anch::msg::MsgException when the configuration is invalid or when the broker is not reachable
   */
  ANCH_MSG_RABBITMQ_EXPORT std::shared_ptr<anch::msg::Connection>
  connect(const anch::msg::ConnectionConfiguration& configuration);

  /*!
   * Capabilities of the RabbitMQ provider: everything but \c DELAY (plugin)
   *
   * \return the capabilities
   */
  ANCH_MSG_RABBITMQ_EXPORT anch::msg::Capabilities capabilities();

}

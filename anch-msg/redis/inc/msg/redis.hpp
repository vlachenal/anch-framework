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

#include "anch-msg-redis-export.hpp"

#include "msg/capabilities.hpp"
#include "msg/connection.hpp"
#include "msg/connectionFactory.hpp"

#include <memory>

namespace anch::msg::redis {

  /*!
   * Connect to a Redis or Valkey server: streams and consumer groups (anch-network connections, commands and replies
   * of hiredis)
   *
   * Parameters of the configuration:
   * - \c url : \c redis://[user:password\@]host:6379[/database] (\c redis://localhost:6379/0 by default) ;
   *   \c rediss:// for TLS (anch-network \ref anch::network::TlsSocket "TlsSocket", TLS provider of anch-crypto): the
   *   server certificate and host name are verified ;
   * - \c tls-ca : trusted authorities (PEM file or directory) of TLS URLs, those of the system by default ;
   * - \c tls-cert and \c tls-key : client certificate and its private key (PEM), for mutual authentication ;
   * - \c tls-key-password : password of an encrypted \c tls-key ;
   * - \c tls-verify : \c true (default) ; \c false accepts any server certificate (tests only: a warning is
   *   logged) ;
   * - \c key-prefix : prefix of the streams keys, none by default ;
   * - \c dead-letter-stream : stream of rejected messages, \c anch.msg.dead-letter by default ;
   * - \c claim-idle : delay in milliseconds after which a message which is not acknowledged by its consumer (stopped
   *   process) is delivered to another receiver of its group, 30000 by default ;
   * - \c max-length : approximate maximum length of streams (\c MAXLEN \c ~ ), none by default ;
   * - \c prefetch : messages read at once by a receiver, 10 by default ;
   * - \c consumer : prefix of consumers names, \c \<host\>.\<pid\> by default ;
   * - \c commands : \c auto (default: commands of the server are detected) or \c compatible (commands of Redis 6.2
   *   and Valkey only).
   *
   * Queues and topics are streams of the same name (a queue and a topic with the same name are the same stream). A
   * queue is read by the group \c anch.queue from the beginning of its stream ; a durable subscription by the group
   * of its name, created at the end of the stream with its first receiver ; a temporary subscription by a group of its
   * own, deleted when its receiver is closed. Durable subscriptions have to be shared: Redis cannot ensure that a
   * subscription has a single receiver.
   *
   * Messages are acknowledged with \c XACKDEL \c ACKED when the server has it (entries are deleted when every group
   * has acknowledged them), \c XACK otherwise. With \c XNACK (Redis 8.8), a message rejected with new delivery and
   * the messages which are not processed when a receiver is closed are given back to their group and delivered again
   * at once, to any receiver ; otherwise, a message rejected with new delivery is delivered again by its receiver and
   * the messages of a closed receiver are delivered again after \c claim-idle . Messages rejected without new delivery
   * are copied to the dead letter stream. Expired messages are discarded by receivers.
   *
   * Each session has its own Redis connection (sessions are confined to a thread), shared by its receivers.
   * Transacted sessions send their messages and acknowledgements in \c MULTI / \c EXEC when they are committed.
   *
   * \param configuration the connection configuration
   *
   * \return the connection
   *
   * \throw anch::msg::MsgException when the configuration is invalid or when the server is not reachable
   */
  ANCH_MSG_REDIS_EXPORT std::shared_ptr<anch::msg::Connection>
  connect(const anch::msg::ConnectionConfiguration& configuration);

  /*!
   * Capabilities of the Redis provider: everything but \c PRIORITY and \c DELAY (dead letter stream and expiration
   * by the driver)
   *
   * \return the capabilities
   */
  ANCH_MSG_REDIS_EXPORT anch::msg::Capabilities capabilities();

}

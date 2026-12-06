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

#include "anch-msg-stomp-export.hpp"

#include "msg/capabilities.hpp"
#include "msg/connection.hpp"
#include "msg/connectionFactory.hpp"

#include <memory>
#include <string_view>

namespace anch::msg::stomp {

  /*!
   * \brief STOMP brokers: conventions of their headers and capabilities
   *
   * \since 0.3
   */
  enum class Broker {
    /*! RabbitMQ (plugin \c rabbitmq_stomp ): every capability but \c DELAY */
    RABBITMQ,
    /*! ActiveMQ Classic: no \c SHARED_SUBSCRIPTIONS , \c PRIORITY nor \c DELAY */
    ACTIVEMQ,
    /*! ActiveMQ Artemis: every capability but \c DELAY */
    ARTEMIS,
    /*! STOMP 1.2 only: queues, topics, acknowledgements, transactions, properties (no expiration) */
    GENERIC
  };

  /*!
   * Broker of its configuration name
   *
   * \param name \c rabbitmq , \c activemq , \c artemis or \c generic
   *
   * \return the broker
   *
   * \throw anch::msg::MsgException when the name is unknown
   */
  ANCH_MSG_STOMP_EXPORT anch::msg::stomp::Broker brokerOf(std::string_view name);

  /*!
   * Connect to a broker with STOMP 1.2 (anch-network, without external dependency)
   *
   * Parameters of the configuration:
   * - \c url : \c stomp://user:password\@host:61613/vhost (\c stomp://guest:guest\@localhost:61613/ by default) ;
   *   the path is the virtual host (\c host header: RabbitMQ virtual host, \c / by default ; the host name for
   *   other brokers) ; \c stomp+ssl:// (or \c stomps:// , port 61614 by default) for TLS (anch-network
   *   \ref anch::network::TlsSocket "TlsSocket", TLS provider of anch-crypto): the broker certificate and host name
   *   are verified ;
   * - \c tls-ca : trusted authorities (PEM file or directory) of TLS URLs, those of the system by default ;
   * - \c tls-cert and \c tls-key : client certificate and its private key (PEM), for mutual authentication ;
   * - \c tls-key-password : password of an encrypted \c tls-key ;
   * - \c tls-verify : \c true (default) ; \c false accepts any broker certificate (tests only: a warning is
   *   logged) ;
   * - \c broker : \c rabbitmq (default), \c activemq , \c artemis or \c generic ;
   * - \c prefetch : unacknowledged messages sent in advance to each receiver (RabbitMQ and ActiveMQ), 10 by default ;
   * - \c receipts : \c true (default) to wait for the broker receipt of each sending ;
   * - \c persistent : \c true (default) to store messages on disk ;
   * - \c dead-letter-queue : queue of rejected messages: \c anch.msg.dead-letter by default (RabbitMQ, generic),
   *   \c ActiveMQ.DLQ (ActiveMQ, fixed by the broker) or \c DLQ (Artemis) ;
   * - \c queue-expires : delay in milliseconds after which an unused queue is deleted (RabbitMQ), none by default ;
   * - \c client-id : prefix of the client identifiers of durable subscriptions (ActiveMQ, Artemis), \c anch by
   *   default.
   *
   * Each session has its own STOMP connection (sessions are confined to a thread). Receivers of durable subscriptions
   * of ActiveMQ and Artemis have their own connection, whose client identifier is derived from the subscription
   * (\c \<client-id\>.\<topic\>.\<subscription\> ): their acknowledgements are not part of session transactions.
   * RabbitMQ receivers have their own connection too, except in transacted sessions: RabbitMQ delivers again the
   * unacknowledged messages of a closed subscription only when its connection is closed (in a transacted session, when
   * the session is closed).
   *
   * A message rejected with new delivery stays unacknowledged on the broker and is delivered again by its receiver
   * after the messages it has already received, with its delivery count. A message rejected without new delivery
   * goes to the dead letter queue.
   *
   * \param configuration the connection configuration
   *
   * \return the connection
   *
   * \throw anch::msg::MsgException when the configuration is invalid or when the broker is not reachable
   */
  ANCH_MSG_STOMP_EXPORT std::shared_ptr<anch::msg::Connection>
  connect(const anch::msg::ConnectionConfiguration& configuration);

  /*!
   * Capabilities of a broker
   *
   * \param broker the broker
   *
   * \return the capabilities
   */
  ANCH_MSG_STOMP_EXPORT anch::msg::Capabilities capabilities(anch::msg::stomp::Broker broker);

}

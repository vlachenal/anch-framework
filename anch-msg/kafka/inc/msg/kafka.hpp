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

#include "anch-msg-kafka-export.hpp"

#include "msg/capabilities.hpp"
#include "msg/connection.hpp"
#include "msg/connectionFactory.hpp"

#include <memory>

namespace anch::msg::kafka {

  /*!
   * How queues are read
   *
   * \since 0.3
   */
  enum class QueueMode {
    /*! Consumer groups: each partition is read by one receiver, positions are committed by partition */
    CONSUMER_GROUP,
    /*! Share groups (Kafka 4.2, preview in librdkafka): message by message acknowledgement and delivery count */
    SHARE
  };

  /*!
   * \c true when the driver is built with share groups (librdkafka with the share consumer)
   *
   * \return \c true when \c queues=share is available
   */
  ANCH_MSG_KAFKA_EXPORT bool shareGroupsAvailable() noexcept;

  /*!
   * Connect to Apache Kafka brokers (librdkafka)
   *
   * Parameters of the configuration:
   * - \c url : \c kafka://host:9092[,host:port...] (\c kafka://localhost:9092 by default), \c kafka+ssl:// for TLS ;
   *   the user and password of the URL (\c kafka://user:password\@host:9092 ) are used with SASL PLAIN ;
   * - \c queues : \c consumer-group (default) or \c share (share groups, Kafka 4.2, see shareGroupsAvailable()) ;
   * - \c group-prefix : prefix of the consumer groups names, none by default ;
   * - \c dead-letter-topic : topic of rejected messages, \c anch.msg.dead-letter by default ;
   * - \c create-topics : \c true (default) to create missing topics at their first use ; \c false : the topics have
   *   to exist ;
   * - \c partitions and \c replication : partitions and replication factor of the created topics, those of the
   *   broker by default ;
   * - \c kafka.\<property\> : librdkafka property (\c kafka.ssl.ca.location , \c kafka.sasl.mechanism ,
   *   \c kafka.linger.ms , ...), set after the driver ones ; an unknown property is a configuration error.
   *
   * Queues and topics are Kafka topics of the same name (a queue and a topic with the same name are the same Kafka
   * topic). A queue is read by the consumer group \c \<group-prefix\>queue.\<name\> from the beginning ; a durable
   * subscription by the group \c \<group-prefix\>\<topic\>.\<subscription\> from the end of the topic when it is
   * created ; a temporary subscription by a group of its own, deleted when its receiver is closed. Durable
   * subscriptions have to be shared: Kafka cannot ensure that a subscription has a single receiver. The group key of
   * messages is their Kafka key (messages with the same key are kept in order).
   *
   * With consumer groups, the position of a partition is committed when all its previous messages are acknowledged ;
   * a message rejected with new delivery is read again with the following messages of its partition (their delivery
   * counts are those of the receiver). With share groups, messages are acknowledged one by one and their delivery
   * count is the broker one ; the previous messages have to be acknowledged before reading new ones. Messages rejected
   * without new delivery are copied to the dead letter topic. Expired messages are discarded by receivers.
   *
   * Sending waits for the broker acknowledgement (idempotent producer). TLS and SASL are handled by librdkafka.
   *
   * \param configuration the connection configuration
   *
   * \return the connection
   *
   * \throw anch::msg::MsgException when the configuration is invalid or when the brokers are not reachable
   */
  ANCH_MSG_KAFKA_EXPORT std::shared_ptr<anch::msg::Connection>
  connect(const anch::msg::ConnectionConfiguration& configuration);

  /*!
   * Capabilities of the Kafka provider: queues, topics, durable and shared subscriptions, acknowledgements, new
   * delivery, dead letter (by the driver), expiration (by the driver), properties ; delivery count with share groups
   *
   * \param mode how queues are read
   *
   * \return the capabilities
   */
  ANCH_MSG_KAFKA_EXPORT anch::msg::Capabilities capabilities(anch::msg::kafka::QueueMode mode);

}

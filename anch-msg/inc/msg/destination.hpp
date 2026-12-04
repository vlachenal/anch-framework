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

#include <string>
#include <variant>

namespace anch::msg {

  /*!
   * \brief Point-to-point destination
   *
   * Each message sent to a queue is received by one receiver: receivers of a queue compete for its messages.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  struct Queue {

    /*! Queue name */
    std::string name;

    /*!
     * Equality operator
     *
     * \param other the queue to compare
     *
     * \return \c true when queues have the same name
     */
    bool operator==(const Queue& other) const = default;

  };

  /*!
   * \brief Publish / subscribe destination
   *
   * Each message sent to a topic is received by every subscription of the topic (see \ref Subscription).
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  struct Topic {

    /*! Topic name */
    std::string name;

    /*!
     * Equality operator
     *
     * \param other the topic to compare
     *
     * \return \c true when topics have the same name
     */
    bool operator==(const Topic& other) const = default;

  };

  /*!
   * \brief Where messages are sent: a queue or a topic
   *
   * \since 0.3
   */
  using Destination = std::variant<anch::msg::Queue, anch::msg::Topic>;

  /*!
   * \brief Subscription to a topic
   *
   * - without name: temporary subscription, which receives the messages sent while its receiver is open ;
   * - with a name: durable subscription (capability \c DURABLE_SUBSCRIPTIONS ), which keeps the messages sent while it
   *   has no receiver, until \ref Session::unsubscribe ;
   * - shared (capability \c SHARED_SUBSCRIPTIONS , with a name): its receivers compete for its messages, as receivers
   *   of a queue ; a subscription which is not shared has at most one receiver.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  struct Subscription {

    /*! Subscribed topic */
    anch::msg::Topic topic{};

    /*! Subscription name (empty for a temporary subscription) */
    std::string name{};

    /*! \c true when several receivers share the subscription */
    bool shared = false;

    /*!
     * Equality operator
     *
     * \param other the subscription to compare
     *
     * \return \c true when subscriptions are equal
     */
    bool operator==(const Subscription& other) const = default;

  };

  /*!
   * \brief Where messages are received from: a queue or a topic subscription
   *
   * \since 0.3
   */
  using Source = std::variant<anch::msg::Queue, anch::msg::Subscription>;

  /*!
   * Destination description, for messages: \c queue:name or \c topic:name
   *
   * \param destination the destination
   *
   * \return the description
   */
  std::string toString(const anch::msg::Destination& destination);

  /*!
   * Source description, for messages: \c queue:name , \c topic:name (temporary subscription) or
   * \c topic:name/subscription
   *
   * \param source the source
   *
   * \return the description
   */
  std::string toString(const anch::msg::Source& source);

}

#include "msg/impl/destination.hpp"

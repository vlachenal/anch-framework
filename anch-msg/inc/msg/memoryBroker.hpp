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

#include "msg/capabilities.hpp"
#include "msg/connection.hpp"

#include <memory>
#include <string_view>

namespace anch::msg::detail {

  struct MemoryState;

}

namespace anch::msg {

  /*!
   * \brief In-process messaging provider
   *
   * Queues and topics of a broker live in the process, as long as the broker or one of its connections: they are
   * created at their first use. Messages are not serialized again (their body is already serialized) and are lost at
   * the end of the process.
   *
   * Capabilities: everything but \c TRANSACTIONS . Rejected messages are sent to the \ref DEAD_LETTER_QUEUE queue
   * (messages rejected from this queue are dropped). Named subscriptions are durable while the broker lives.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_MSG_EXPORT MemoryBroker {

    // Attributes +
  public:
    /*! Dead letter queue name */
    static constexpr std::string_view DEAD_LETTER_QUEUE = "anch.msg.dead-letter";

  private:
    /*! Queues and topics, shared with connections */
    std::shared_ptr<anch::msg::detail::MemoryState> _state;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref MemoryBroker constructor
     */
    MemoryBroker();

    /*!
     * Prohibits \ref MemoryBroker copy constructor
     */
    MemoryBroker(const MemoryBroker&) = delete;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref MemoryBroker destructor
     */
    ~MemoryBroker() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Connect to the broker
     *
     * \return a new connection
     */
    std::shared_ptr<anch::msg::Connection> connect();

    /*!
     * Capabilities of the memory provider
     *
     * \return the capabilities
     */
    static anch::msg::Capabilities capabilities();
    // Methods -

  };

}

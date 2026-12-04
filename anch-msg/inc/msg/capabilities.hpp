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

#include <bitset>
#include <cstdint>
#include <initializer_list>
#include <string_view>

namespace anch::msg {

  /*!
   * \brief Messaging provider capability
   *
   * Each connection declares the capabilities of its provider: using an absent capability raises a
   * \ref MsgException , it is never silently ignored.
   *
   * \since 0.3
   */
  enum class Capability: uint8_t {
    /*! Queues (point-to-point) */
    QUEUES,
    /*! Topics (publish / subscribe) */
    TOPICS,
    /*! Named subscriptions, which keep messages while they have no receiver */
    DURABLE_SUBSCRIPTIONS,
    /*! Subscriptions shared by several receivers */
    SHARED_SUBSCRIPTIONS,
    /*! Acknowledgement after processing, message by message (\c CLIENT acknowledgement mode) */
    ACKNOWLEDGE,
    /*! Immediate new delivery of a rejected message */
    REQUEUE,
    /*! Rejected messages are moved to a dead letter queue */
    DEAD_LETTER,
    /*! Exact delivery count (otherwise only "delivered again") */
    DELIVERY_COUNT,
    /*! Message priority (0 to 9) */
    PRIORITY,
    /*! Message time to live */
    EXPIRATION,
    /*! Delayed delivery */
    DELAY,
    /*! Message properties */
    PROPERTIES,
    /*! Local transactions on sends and receptions of a session */
    TRANSACTIONS
  };

  /*!
   * Capability name
   *
   * \param capability the capability
   *
   * \return its name, as declared in \ref Capability
   */
  constexpr std::string_view toString(anch::msg::Capability capability) noexcept;

  /*!
   * \brief Capabilities of a messaging provider
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class Capabilities {

    // Attributes +
  private:
    /*! Capabilities flags, indexed by \ref Capability */
    std::bitset<static_cast<std::size_t>(anch::msg::Capability::TRANSACTIONS) + 1> _flags;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Capabilities default constructor: no capability
     */
    Capabilities() noexcept = default;

    /*!
     * \ref Capabilities constructor
     *
     * \param capabilities the capabilities
     */
    Capabilities(std::initializer_list<anch::msg::Capability> capabilities) noexcept;
    // Constructors -

    // Methods +
  public:
    /*!
     * Check capability
     *
     * \param capability the capability
     *
     * \return \c true when the capability is available
     */
    bool has(anch::msg::Capability capability) const noexcept;

    /*!
     * Add capability
     *
     * \param capability the capability
     *
     * \return \c this
     */
    Capabilities& add(anch::msg::Capability capability) noexcept;

    /*!
     * Remove capability
     *
     * \param capability the capability
     *
     * \return \c this
     */
    Capabilities& remove(anch::msg::Capability capability) noexcept;

    /*!
     * Check that a capability is available
     *
     * \param capability the capability
     * \param usage what needs the capability, for the error message
     *
     * \throw anch::msg::MsgException when the capability is not available (not fatal)
     */
    void require(anch::msg::Capability capability, std::string_view usage) const;
    // Methods -

  };

}

#include "msg/impl/capabilities.hpp"

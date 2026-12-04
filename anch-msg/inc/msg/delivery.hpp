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

#include "msg/message.hpp"

#include <any>
#include <cstdint>

namespace anch::msg {

  class Receiver;

  /*!
   * \brief Received message, not yet settled
   *
   * A delivery is settled once, by \ref acknowledge (processed) or \ref reject . In \c AUTO and \c DUPS_OK
   * acknowledgement modes, \ref Receiver::receive acknowledges it before returning it. A delivery which is not settled
   * when its receiver is closed is delivered again.
   *
   * A delivery is valid while its receiver is open, in the thread of its session.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_MSG_EXPORT Delivery {
    friend class anch::msg::Receiver;

    // Attributes +
  private:
    /*! Receiver which settles the delivery */
    anch::msg::Receiver* _receiver;

    /*! Received message */
    anch::msg::Message _message;

    /*! Delivery count (1 for the first delivery) */
    uint32_t _deliveryCount;

    /*! Provider delivery token (AMQP delivery tag, Kafka offset, ...) */
    std::any _token;

    /*! \c true once acknowledged or rejected */
    bool _settled;
    // Attributes -

    // Constructors +
  private:
    /*!
     * \ref Delivery constructor (see \ref Receiver::makeDelivery )
     *
     * \param receiver the receiver
     * \param message the received message
     * \param deliveryCount the delivery count
     * \param token the provider delivery token
     */
    Delivery(anch::msg::Receiver* receiver, anch::msg::Message message, uint32_t deliveryCount, std::any token);

  public:
    /*!
     * Prohibits \ref Delivery copy constructor
     */
    Delivery(const Delivery&) = delete;

    /*!
     * \ref Delivery move constructor
     *
     * \param other the delivery to move
     */
    Delivery(Delivery&& other) noexcept = default;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref Delivery destructor
     */
    ~Delivery() noexcept;
    // Destructor -

    // Operators +
  public:
    /*!
     * Prohibits \ref Delivery copy assignment
     */
    Delivery& operator=(const Delivery&) = delete;

    /*!
     * \ref Delivery move assignment
     *
     * \param other the delivery to move
     *
     * \return \c this
     */
    Delivery& operator=(Delivery&& other) noexcept = default;
    // Operators -

    // Methods +
  public:
    /*!
     * Acknowledge the message: it has been processed and will not be delivered again
     *
     * \throw anch::msg::MsgException when the delivery is already settled
     */
    void acknowledge();

    /*!
     * Reject the message
     *
     * \param requeue \c true to deliver it again (capability \c REQUEUE ), \c false to drop it or move it to the dead
     *        letter queue of the provider (capability \c DEAD_LETTER )
     *
     * \throw anch::msg::MsgException when the delivery is already settled, or when \c requeue is not available
     */
    void reject(bool requeue);
    // Methods -

    // Accessors +
  public:
    /*!
     * Message getter
     *
     * \return the received message
     */
    const anch::msg::Message& message() const noexcept;

    /*!
     * Delivery count getter
     *
     * \return 1 for the first delivery ; more when the message is delivered again (at least 2 when the provider only
     *         knows that the message has been delivered before, without capability \c DELIVERY_COUNT )
     */
    uint32_t deliveryCount() const noexcept;

    /*!
     * Settlement status getter
     *
     * \return \c true once acknowledged or rejected
     */
    bool isSettled() const noexcept;
    // Accessors -

  };

}

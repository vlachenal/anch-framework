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
#include "msg/delivery.hpp"
#include "msg/destination.hpp"
#include "msg/message.hpp"

#include <any>
#include <chrono>
#include <cstdint>
#include <optional>

namespace anch::msg {

  enum class Acknowledge;

  /*!
   * \brief Messages receiver of a queue or a subscription
   *
   * A receiver belongs to the thread of the session which created it. Messages are pulled with \ref receive ;
   * listeners (\ref Listener ) are built on it.
   *
   * Public methods are not virtual: they check the receiver state and call the protected methods implemented by
   * providers. A provider closes its receiver in its destructor (\ref close is not called by this destructor).
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_MSG_EXPORT Receiver {
    friend class anch::msg::Delivery;

    // Attributes +
  private:
    /*! Queue or subscription */
    anch::msg::Source _source;

    /*! Acknowledgement mode of the session */
    anch::msg::Acknowledge _acknowledge;

    /*! Provider capabilities */
    anch::msg::Capabilities _capabilities;

    /*! \c true once closed */
    bool _closed;
    // Attributes -

    // Constructors +
  protected:
    /*!
     * \ref Receiver constructor
     *
     * \param source the queue or the subscription
     * \param acknowledge the acknowledgement mode of the session
     * \param capabilities the provider capabilities
     */
    Receiver(anch::msg::Source source, anch::msg::Acknowledge acknowledge, const anch::msg::Capabilities& capabilities);

  public:
    /*!
     * Prohibits \ref Receiver copy constructor
     */
    Receiver(const Receiver&) = delete;

    /*!
     * Prohibits \ref Receiver move constructor
     */
    Receiver(Receiver&&) = delete;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref Receiver destructor
     */
    virtual ~Receiver() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Receive a message
     *
     * \param timeout the maximum waiting time
     *
     * \return the delivery, or nothing when no message has been received before \c timeout
     *
     * \throw anch::msg::MsgException on error, or when the receiver is closed
     */
    std::optional<anch::msg::Delivery> receive(std::chrono::milliseconds timeout);

    /*!
     * Receive a message when one is available
     *
     * \return the delivery, or nothing
     *
     * \throw anch::msg::MsgException on error, or when the receiver is closed
     */
    std::optional<anch::msg::Delivery> receiveNoWait();

    /*!
     * Close the receiver: deliveries which are not settled are delivered again
     */
    void close();
    // Methods -

    // Accessors +
  public:
    /*!
     * Source getter
     *
     * \return the queue or the subscription
     */
    const anch::msg::Source& getSource() const noexcept;

    /*!
     * Closed status getter
     *
     * \return \c true once closed
     */
    bool isClosed() const noexcept;
    // Accessors -

    // Provider methods +
  protected:
    /*!
     * Build a delivery
     *
     * \param message the received message
     * \param deliveryCount the delivery count (1 for the first delivery)
     * \param token the provider token, given back to \ref doAcknowledge and \ref doReject
     *
     * \return the delivery
     */
    anch::msg::Delivery makeDelivery(anch::msg::Message message, uint32_t deliveryCount, std::any token);

    /*!
     * Delivery token getter
     *
     * \param delivery the delivery
     *
     * \return the provider token of the delivery
     */
    static const std::any& tokenOf(const anch::msg::Delivery& delivery) noexcept;

    /*!
     * Receive a message
     *
     * \param timeout the maximum waiting time (0 to return at once)
     *
     * \return the delivery (built with \ref makeDelivery ), or nothing
     */
    virtual std::optional<anch::msg::Delivery> doReceive(std::chrono::milliseconds timeout) = 0;

    /*!
     * Acknowledge a delivery
     *
     * \param delivery the delivery
     */
    virtual void doAcknowledge(const anch::msg::Delivery& delivery) = 0;

    /*!
     * Reject a delivery
     *
     * \param delivery the delivery
     * \param requeue \c true to deliver it again, \c false to drop it or move it to the dead letter queue
     */
    virtual void doReject(const anch::msg::Delivery& delivery, bool requeue) = 0;

    /*!
     * Close the receiver: deliveries which are not settled have to be delivered again
     */
    virtual void doClose() = 0;
    // Provider methods -

  private:
    /*!
     * Acknowledge a delivery of this receiver
     *
     * \param delivery the delivery
     */
    void acknowledge(anch::msg::Delivery& delivery);

    /*!
     * Reject a delivery of this receiver
     *
     * \param delivery the delivery
     * \param requeue \c true to deliver it again
     */
    void reject(anch::msg::Delivery& delivery, bool requeue);

  };

}

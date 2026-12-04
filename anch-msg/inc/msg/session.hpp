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
#include "msg/destination.hpp"
#include "msg/message.hpp"
#include "msg/receiver.hpp"

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>

namespace anch::msg {

  /*!
   * \brief Acknowledgement mode of a session
   *
   * \since 0.3
   */
  enum class Acknowledge {
    /*! Received messages are acknowledged by \ref Receiver::receive (listeners acknowledge after processing) */
    AUTO,
    /*! Received messages are acknowledged by \ref Delivery::acknowledge (capability \c ACKNOWLEDGE ) */
    CLIENT,
    /*! As \c AUTO , providers may acknowledge by batches: messages may be delivered twice */
    DUPS_OK
  };

  /*!
   * \brief Sending options
   *
   * Each option needs its capability.
   *
   * \since 0.3
   */
  struct SendOptions {

    /*! Priority, from 0 (lowest) to 9 (highest), 4 by default (capability \c PRIORITY ) */
    std::optional<uint8_t> priority{};

    /*! Time to live from sending: the message is dropped when it is not received before (capability \c EXPIRATION ) */
    std::optional<std::chrono::milliseconds> timeToLive{};

    /*! Delivery delay from sending (capability \c DELAY ) */
    std::optional<std::chrono::milliseconds> delay{};

  };

  /*!
   * \brief Messaging session
   *
   * A session sends messages and creates receivers. It is confined to one thread (an AMQP channel, a Kafka consumer,
   * ...): use one session per thread.
   *
   * Public methods are not virtual: they check capabilities and call the protected methods implemented by providers.
   * A provider closes its session in its destructor (\ref close is not called by this destructor).
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_MSG_EXPORT Session {

    // Attributes +
  private:
    /*! Acknowledgement mode */
    anch::msg::Acknowledge _acknowledge;

    /*! \c true for a transacted session */
    bool _transacted;

    /*! Provider capabilities */
    anch::msg::Capabilities _capabilities;

    /*! \c true once closed */
    bool _closed;
    // Attributes -

    // Constructors +
  protected:
    /*!
     * \ref Session constructor
     *
     * \param acknowledge the acknowledgement mode
     * \param transacted \c true for a transacted session
     * \param capabilities the provider capabilities
     */
    Session(anch::msg::Acknowledge acknowledge, bool transacted, const anch::msg::Capabilities& capabilities);

  public:
    /*!
     * Prohibits \ref Session copy constructor
     */
    Session(const Session&) = delete;

    /*!
     * Prohibits \ref Session move constructor
     */
    Session(Session&&) = delete;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref Session destructor
     */
    virtual ~Session() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Send a message. Its identifier (UUID v7) and timestamp are set when they are not.
     *
     * \param destination the destination
     * \param message the message
     * \param options the sending options
     *
     * \throw anch::msg::MsgException on error, or when an option or the destination is not supported
     * \throw std::invalid_argument when the priority is greater than 9
     */
    void send(const anch::msg::Destination& destination, anch::msg::Message& message,
	      const anch::msg::SendOptions& options = {});

    /*!
     * Send a value serialized by a codec
     *
     * \tparam C the codec
     * \tparam T the value type
     *
     * \param destination the destination
     * \param value the value
     * \param options the sending options
     *
     * \return the sent message identifier
     *
     * \throw anch::msg::MsgException on error, or when an option or the destination is not supported
     */
    template<typename C, typename T>
    requires anch::codec::Serializer<C, T>
    anch::UUID send(const anch::msg::Destination& destination, const T& value,
		    const anch::msg::SendOptions& options = {});

    /*!
     * Create a receiver
     *
     * \param source the queue or the subscription
     *
     * \return the receiver, which belongs to this session thread
     *
     * \throw anch::msg::MsgException on error, when the source is not supported, or when a subscription which is not
     *        shared already has a receiver
     * \throw std::invalid_argument when a shared subscription has no name
     */
    std::unique_ptr<anch::msg::Receiver> receiver(const anch::msg::Source& source);

    /*!
     * Delete a durable subscription and its messages
     *
     * \param subscription the subscription
     *
     * \throw anch::msg::MsgException on error, or when the subscription has receivers
     * \throw std::invalid_argument when the subscription has no name
     */
    void unsubscribe(const anch::msg::Subscription& subscription);

    /*!
     * Commit the sendings and receptions of a transacted session
     *
     * \throw anch::msg::MsgException on error, or when the session is not transacted
     */
    void commit();

    /*!
     * Roll back the sendings and receptions of a transacted session
     *
     * \throw anch::msg::MsgException on error, or when the session is not transacted
     */
    void rollback();

    /*!
     * Close the session. Its receivers have to be closed before.
     */
    void close();
    // Methods -

    // Accessors +
  public:
    /*!
     * Acknowledgement mode getter
     *
     * \return the acknowledgement mode
     */
    anch::msg::Acknowledge getAcknowledge() const noexcept;

    /*!
     * Transacted status getter
     *
     * \return \c true for a transacted session
     */
    bool isTransacted() const noexcept;

    /*!
     * Closed status getter
     *
     * \return \c true once closed
     */
    bool isClosed() const noexcept;

    /*!
     * Capabilities getter
     *
     * \return the provider capabilities
     */
    const anch::msg::Capabilities& capabilities() const noexcept;
    // Accessors -

    // Provider methods +
  protected:
    /*!
     * Send a message (identifier and timestamp are set, options are supported)
     *
     * \param destination the destination
     * \param message the message
     * \param options the sending options
     */
    virtual void doSend(const anch::msg::Destination& destination, const anch::msg::Message& message,
			const anch::msg::SendOptions& options) = 0;

    /*!
     * Create a receiver (source is supported)
     *
     * \param source the queue or the subscription
     *
     * \return the receiver
     */
    virtual std::unique_ptr<anch::msg::Receiver> makeReceiver(const anch::msg::Source& source) = 0;

    /*!
     * Delete a durable subscription
     *
     * \param subscription the subscription
     */
    virtual void doUnsubscribe(const anch::msg::Subscription& subscription) = 0;

    /*!
     * Commit the transaction
     */
    virtual void doCommit() = 0;

    /*!
     * Roll back the transaction
     */
    virtual void doRollback() = 0;

    /*!
     * Close the session
     */
    virtual void doClose() = 0;
    // Provider methods -

  private:
    /*!
     * Check that the session is open
     *
     * \throw anch::msg::MsgException when the session is closed
     */
    void checkOpen() const;

  };

}

#include "msg/impl/session.hpp"

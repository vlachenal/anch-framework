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

#include "events/event.hpp"
#include "events/eventBus.hpp"
#include "events/observable.hpp"
#include "events/observer.hpp"

#include "msg/connection.hpp"
#include "msg/destination.hpp"
#include "msg/listener.hpp"
#include "msg/message.hpp"
#include "msg/session.hpp"

#include <concepts>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <string_view>

namespace anch::msg {

  /*!
   * Header added to the events received by \ref EventSubscriber : description of their source (\c queue:name ,
   * \c topic:name or \c topic:name/subscription ). \ref EventPublisher does not send these events again.
   *
   * \since 0.3
   */
  inline constexpr std::string_view EVENT_SOURCE_HEADER = "x-anch-msg-source";

  /*!
   * \brief Options of \ref EventPublisher
   *
   * \since 0.3
   */
  struct EventPublisherOptions {

    /*! Sending options of every event */
    anch::msg::SendOptions send{};

    /*! \c true to send the events received by an \ref EventSubscriber (header \ref EVENT_SOURCE_HEADER ) */
    bool forwardReceived = false;

  };

}

namespace anch::msg::detail {

  /*!
   * \brief Sending part of \ref anch::msg::EventPublisher which does not depend on the event type
   *
   * Its session is created at the first sending, and again after a fatal error. Sendings are serialized by a mutex.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_MSG_EXPORT EventSender {

    // Attributes +
  private:
    /*! Connection */
    std::shared_ptr<anch::msg::Connection> _connection;

    /*! Destination */
    anch::msg::Destination _destination;

    /*! Sending options */
    anch::msg::SendOptions _options;

    /*! Session (created at the first sending) */
    std::unique_ptr<anch::msg::Session> _session;

    /*! Session mutex */
    std::mutex _mutex;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref EventSender constructor
     *
     * \param connection the connection
     * \param destination the destination
     * \param options the sending options
     */
    EventSender(std::shared_ptr<anch::msg::Connection> connection, anch::msg::Destination destination,
		anch::msg::SendOptions options);

    /*!
     * Prohibits \ref EventSender copy constructor
     */
    EventSender(const EventSender&) = delete;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref EventSender destructor: closes the session
     */
    ~EventSender() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Send a message
     *
     * \param message the message
     *
     * \throw anch::msg::MsgException on error (the session is closed after a fatal error)
     */
    void send(anch::msg::Message& message);

    /*!
     * Log a sending error (logger \c anch::msg::EventPublisher )
     *
     * \param error the error
     */
    void logError(std::exception_ptr error) const noexcept;
    // Methods -

  };

}

namespace anch::msg {

  /*!
   * \brief Sends the events of an anch-events bus or observable to a queue or a topic
   *
   * Each event body is serialized with the codec \c C , event headers become message properties. Events received by
   * an \ref EventSubscriber (header \ref EVENT_SOURCE_HEADER ) are not sent again unless
   * \ref EventPublisherOptions::forwardReceived is set: a bus which publishes to and subscribes to the same topic does
   * not loop.
   *
   * Events are sent at most once: \ref handle can not fail (anch-events), a sending error is logged (anch-log,
   * logger \c anch::msg::EventPublisher ), given to the error handler, and the event is lost. The session is created
   * again after a fatal error. Sendings are synchronous, in the thread of the bus or of the notifier, and serialized
   * (one session).
   *
   * \tparam T the event type
   * \tparam C the codec of the event body
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  template<typename T, typename C>
  requires anch::codec::Serializer<C, T>
  class EventPublisher: public anch::events::Observer<T> {

    // Attributes +
  private:
    /*! Sending part */
    anch::msg::detail::EventSender _sender;

    /*! \c true to send received events */
    bool _forwardReceived;

    /*! Error handler */
    std::function<void(const anch::events::Event<T>&, std::exception_ptr)> _errorHandler;

    /*! Observed bus (unsubscribed by destructor) */
    anch::events::EventBus<T>* _bus;

    /*! Observed observable (unsubscribed by destructor) */
    anch::events::Observable<T>* _observable;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref EventPublisher constructor: the application registers it as observer
     *
     * \param connection the connection
     * \param destination the queue or the topic
     * \param options the options
     */
    EventPublisher(std::shared_ptr<anch::msg::Connection> connection, anch::msg::Destination destination,
		   const anch::msg::EventPublisherOptions& options = {});

    /*!
     * \ref EventPublisher constructor which observes a bus
     *
     * \param connection the connection
     * \param destination the queue or the topic
     * \param bus the bus
     * \param options the options
     */
    EventPublisher(std::shared_ptr<anch::msg::Connection> connection, anch::msg::Destination destination,
		   anch::events::EventBus<T>& bus, const anch::msg::EventPublisherOptions& options = {});

    /*!
     * \ref EventPublisher constructor which observes an observable
     *
     * \param connection the connection
     * \param destination the queue or the topic
     * \param observable the observable
     * \param options the options
     */
    EventPublisher(std::shared_ptr<anch::msg::Connection> connection, anch::msg::Destination destination,
		   anch::events::Observable<T>& observable, const anch::msg::EventPublisherOptions& options = {});

    /*!
     * Prohibits \ref EventPublisher copy constructor
     */
    EventPublisher(const EventPublisher&) = delete;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref EventPublisher destructor: stops observing the bus or the observable given to the constructor
     */
    virtual ~EventPublisher() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Send an event
     *
     * \param event the event
     */
    virtual void handle(const anch::events::Event<T>& event) noexcept override;

    /*!
     * Set the error handler, called with the event and the error when an event can not be sent. To be set before the
     * first event.
     *
     * \param handler the error handler
     */
    void onError(std::function<void(const anch::events::Event<T>&, std::exception_ptr)> handler);
    // Methods -

  };

  /*!
   * \brief Gives the messages of a queue or a subscription to an anch-events bus or observable
   *
   * A \ref Listener deserializes each message body with one of the codecs \c Cs (chosen by the message content type),
   * copies the message properties in the event headers, adds \ref EVENT_SOURCE_HEADER , then fires the event on the
   * bus (asynchronous processing) or notifies the observers of the observable (synchronous processing). The message
   * is acknowledged afterwards. A message whose body is invalid is rejected without new delivery (dead letter queue).
   *
   * \tparam T the event type (default constructible)
   * \tparam Cs the codecs accepted for the event body
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  template<typename T, typename... Cs>
  requires (sizeof...(Cs) > 0) && (anch::codec::Deserializer<Cs, T> && ...) && std::default_initializable<T>
  class EventSubscriber {

    // Attributes +
  private:
    /*! Listener */
    anch::msg::Listener _listener;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref EventSubscriber constructor which fires events on a bus. Processing starts with \ref start .
     *
     * \param connection the connection
     * \param source the queue or the subscription
     * \param bus the bus
     * \param options the listener options
     */
    EventSubscriber(std::shared_ptr<anch::msg::Connection> connection, anch::msg::Source source,
		    anch::events::EventBus<T>& bus, anch::msg::ListenerOptions options = {});

    /*!
     * \ref EventSubscriber constructor which notifies the observers of an observable. Processing starts with
     * \ref start .
     *
     * \param connection the connection
     * \param source the queue or the subscription
     * \param observable the observable
     * \param options the listener options
     */
    EventSubscriber(std::shared_ptr<anch::msg::Connection> connection, anch::msg::Source source,
		    anch::events::Observable<T>& observable, anch::msg::ListenerOptions options = {});

    /*!
     * Prohibits \ref EventSubscriber copy constructor
     */
    EventSubscriber(const EventSubscriber&) = delete;
    // Constructors -

    // Methods +
  public:
    /*!
     * Start processing (nothing is done when already started)
     */
    void start();

    /*!
     * Stop processing (see \ref Listener::stop )
     */
    void stop();

    /*!
     * Running status getter
     *
     * \return \c true when started
     */
    bool isRunning();
    // Methods -

  private:
    /*!
     * Event of a message
     *
     * \param message the message
     * \param source the source description
     *
     * \return the event
     *
     * \throw anch::msg::InvalidBody when the body can not be deserialized
     */
    static anch::events::Event<T> eventOf(const anch::msg::Message& message, const std::string& source);

  };

}

#include "msg/impl/events.hpp"

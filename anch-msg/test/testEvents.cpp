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
#include "msg/events.hpp"
#include "msg/memoryBroker.hpp"
#include "codec/text.hpp"

#include "ut/assert.hpp"
#include "ut/unit.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <thread>
#include <vector>

using anch::codec::MediaType;
using anch::codec::Text;
using anch::events::Event;
using anch::events::EventBus;
using anch::events::Observable;
using anch::events::Observer;
using anch::msg::Connection;
using anch::msg::EVENT_SOURCE_HEADER;
using anch::msg::EventPublisher;
using anch::msg::EventPublisherOptions;
using anch::msg::EventSubscriber;
using anch::msg::ListenerOptions;
using anch::msg::MemoryBroker;
using anch::msg::Message;
using anch::msg::Queue;
using anch::msg::Receiver;
using anch::msg::Session;
using anch::msg::Subscription;
using anch::msg::Topic;
using namespace std::chrono_literals;

namespace {

  /*! Fast listener options */
  const ListenerOptions OPTIONS{.pollTimeout = 50ms};

  /*!
   * Observer which records the received events
   */
  class Recorder: public Observer<std::string> {
  private:
    /*! Events mutex */
    std::mutex _mutex;
    /*! New event condition */
    std::condition_variable _cv;
    /*! Received events */
    std::vector<Event<std::string>> _events;

  public:
    void handle(const Event<std::string>& event) noexcept override {
      std::lock_guard<std::mutex> lock(_mutex);
      _events.push_back(event);
      _cv.notify_all();
    }

    /*!
     * Wait for a number of events
     *
     * \param count the number of events
     *
     * \return the received events (at least \c count unless the delay expired)
     */
    std::vector<Event<std::string>> wait(std::size_t count) {
      std::unique_lock<std::mutex> lock(_mutex);
      _cv.wait_for(lock, 5s, [this, count]() { return _events.size() >= count; });
      return _events;
    }
  };

  /*!
   * Header value of an event
   *
   * \param event the event
   * \param name the header name
   *
   * \return the value, empty when there is no header
   */
  std::string
  header(const Event<std::string>& event, std::string_view name) {
    auto iter = event.headers.find(std::string(name));
    return iter == event.headers.end() ? std::string() : iter->second;
  }

  /*!
   * Create a durable subscription before its listener: messages sent before the listener thread creates its receiver
   * are kept (a temporary subscription would lose them)
   *
   * \param connection the connection
   * \param subscription the subscription
   */
  void
  subscribe(const std::shared_ptr<Connection>& connection, const Subscription& subscription) {
    std::unique_ptr<Session> session = connection->session();
    session->receiver(subscription)->close();
  }

}

void
testBusToObservable() {
  MemoryBroker broker;
  std::shared_ptr<Connection> connection = broker.connect();
  const Topic topic{"orders"};
  Observable<std::string> received;
  Recorder recorder;
  received.addObserver(recorder);
  const Subscription subscription{topic, "audit"};
  subscribe(connection, subscription);
  EventSubscriber<std::string, Text> subscriber(connection, subscription, received, OPTIONS);
  subscriber.start();
  {
    EventPublisher<std::string, Text> publisher(connection, topic, EventBus<std::string>::getInstance());
    EventBus<std::string>::FireEvent(std::string("order 1"), {{"tenant", "acme"}});
    std::vector<Event<std::string>> events = recorder.wait(1);
    anch::ut::assertThat(events.size() == 1, "One event expected ; found {}", events.size());
    anch::ut::assertThat(events[0].body == "order 1", "Unexpected body {}", events[0].body);
    anch::ut::assertThat(header(events[0], "tenant") == "acme", "Header should be kept");
    anch::ut::assertThat(header(events[0], EVENT_SOURCE_HEADER) == "topic:orders/audit", "Unexpected source {}",
			 header(events[0], EVENT_SOURCE_HEADER));
    anch::ut::assertThat(events[0].headers.size() == 2, "Unexpected headers count {}", events[0].headers.size());
  }
  // Publisher destroyed: no more observer of the bus
  EventBus<std::string>::FireEvent(std::string("order 2"));
  std::this_thread::sleep_for(200ms);
  anch::ut::assertThat(recorder.wait(2).size() == 1, "Destroyed publisher should not send events");
  subscriber.stop();
}

void
testObservableToBus() {
  MemoryBroker broker;
  std::shared_ptr<Connection> connection = broker.connect();
  const Queue queue{"orders"};
  Observable<std::string> source;
  EventPublisher<std::string, Text> publisher(connection, queue, source);
  Recorder recorder;
  EventBus<std::string>::AddObserver(recorder);
  EventSubscriber<std::string, Text> subscriber(connection, queue, EventBus<std::string>::getInstance(), OPTIONS);
  subscriber.start();
  source.notifyObservers(std::string("first"));
  source.notifyObservers(std::string("second"));
  std::vector<Event<std::string>> events = recorder.wait(2);
  subscriber.stop();
  EventBus<std::string>::RemoveObserver(recorder);
  anch::ut::assertThat(events.size() == 2, "Two events expected ; found {}", events.size());
  anch::ut::assertThat(events[0].body == "first" && events[1].body == "second", "Events should keep their order");
  anch::ut::assertThat(header(events[0], EVENT_SOURCE_HEADER) == "queue:orders", "Unexpected source {}",
		       header(events[0], EVENT_SOURCE_HEADER));
}

void
testLoop() {
  MemoryBroker broker;
  std::shared_ptr<Connection> connection = broker.connect();
  const Topic topic{"events"};
  Observable<std::string> bus;
  Recorder recorder;
  bus.addObserver(recorder);
  // Same observable published to and subscribed to the same topic
  EventPublisher<std::string, Text> publisher(connection, topic, bus);
  const Subscription subscription{topic, "loop"};
  subscribe(connection, subscription);
  EventSubscriber<std::string, Text> subscriber(connection, subscription, bus, OPTIONS);
  std::unique_ptr<Session> session = connection->session();
  std::unique_ptr<Receiver> sent = session->receiver(Subscription{topic});
  subscriber.start();
  bus.notifyObservers(std::string("once"));
  std::this_thread::sleep_for(300ms);
  subscriber.stop();
  std::vector<Event<std::string>> events = recorder.wait(2);
  anch::ut::assertThat(events.size() == 2, "Local and received events expected ; found {}", events.size());
  anch::ut::assertThat(sent->receive(100ms).has_value(), "Event should be sent once");
  anch::ut::assertThat(!sent->receive(100ms).has_value(), "Received event should not be sent again");

  // Forwarded when asked
  Observable<std::string> forwarding;
  EventPublisher<std::string, Text> forwarder(connection, topic, forwarding, EventPublisherOptions{.forwardReceived = true});
  forwarding.notifyObservers(std::string("forwarded"), {{std::string(EVENT_SOURCE_HEADER), "queue:other"}});
  std::optional<anch::msg::Delivery> delivery = sent->receive(1s);
  anch::ut::assertThat(delivery.has_value(), "Received event should be forwarded with forwardReceived");
  anch::ut::assertThat(delivery->message().getProperty(EVENT_SOURCE_HEADER) == "queue:other",
		       "Source header should be sent");
}

void
testInvalidBody() {
  MemoryBroker broker;
  std::shared_ptr<Connection> connection = broker.connect();
  const Queue queue{"orders"};
  Observable<std::string> received;
  Recorder recorder;
  received.addObserver(recorder);
  EventSubscriber<std::string, Text> subscriber(connection, queue, received, OPTIONS);
  subscriber.start();
  std::unique_ptr<Session> session = connection->session();
  Message json(R"({"id":1})", MediaType("application", "json"));
  session->send(queue, json);
  std::unique_ptr<Receiver> deadLetters = session->receiver(Queue{std::string(MemoryBroker::DEAD_LETTER_QUEUE)});
  std::optional<anch::msg::Delivery> dead = deadLetters->receive(5s);
  subscriber.stop();
  anch::ut::assertThat(dead.has_value(), "Invalid body should be in the dead letter queue");
  anch::ut::assertThat(dead->message().getBody() == R"({"id":1})", "Unexpected dead letter {}",
		       dead->message().getBody());
  anch::ut::assertThat(recorder.wait(1).empty(), "Invalid body should not be notified");
}

namespace {

  /*!
   * Test provider: sendings fail while failures are asked, fatal errors close sessions
   */
  struct FailingState {
    /*! Mutex */
    std::mutex mutex;
    /*! Next sendings which fail with a fatal error */
    int fatal = 0;
    /*! Sent bodies */
    std::vector<std::string> sent;
    /*! Created sessions */
    int sessions = 0;
  };

  /*!
   * Test session
   */
  class FailingSession: public Session {
  private:
    /*! Provider state */
    std::shared_ptr<FailingState> _state;

  public:
    explicit FailingSession(std::shared_ptr<FailingState> state):
      Session(anch::msg::Acknowledge::AUTO, false, MemoryBroker::capabilities()), _state(std::move(state)) {
      // Nothing to do
    }

    ~FailingSession() noexcept override {
      close();
    }

  protected:
    void doSend(const anch::msg::Destination&, const Message& message, const anch::msg::SendOptions&) override {
      std::lock_guard<std::mutex> lock(_state->mutex);
      if(_state->fatal > 0) {
	--_state->fatal;
	throw anch::msg::MsgException("connection lost", true);
      }
      _state->sent.push_back(message.getBody());
    }

    std::unique_ptr<Receiver> makeReceiver(const anch::msg::Source&) override {
      throw anch::msg::MsgException("not supported");
    }

    void doUnsubscribe(const Subscription&) override {
      // Nothing to do
    }

    void doCommit() override {
      // Nothing to do
    }

    void doRollback() override {
      // Nothing to do
    }

    void doClose() override {
      // Nothing to do
    }
  };

  /*!
   * Test connection
   */
  class FailingConnection: public Connection {
  private:
    /*! Provider state */
    std::shared_ptr<FailingState> _state;

  public:
    explicit FailingConnection(std::shared_ptr<FailingState> state):
      Connection(MemoryBroker::capabilities()), _state(std::move(state)) {
      // Nothing to do
    }

    ~FailingConnection() noexcept override {
      close();
    }

  protected:
    std::unique_ptr<Session> makeSession(anch::msg::Acknowledge, bool) override {
      std::lock_guard<std::mutex> lock(_state->mutex);
      ++_state->sessions;
      return std::make_unique<FailingSession>(_state);
    }

    bool checkConnection() const noexcept override {
      return true;
    }

    void doClose() override {
      // Nothing to do
    }
  };

}

void
testSendError() {
  std::shared_ptr<FailingState> state = std::make_shared<FailingState>();
  Observable<std::string> source;
  EventPublisher<std::string, Text> publisher(std::make_shared<FailingConnection>(state), Queue{"orders"}, source);
  std::vector<std::string> failed;
  publisher.onError([&failed](const Event<std::string>& event, std::exception_ptr error) {
    anch::ut::assertThat(error != nullptr, "Error expected");
    failed.push_back(event.body);
    throw std::runtime_error("ignored");
  });
  source.notifyObservers(std::string("first"));
  state->fatal = 1;
  source.notifyObservers(std::string("lost"));
  source.notifyObservers(std::string("second"));
  anch::ut::assertThat(failed == std::vector<std::string>{"lost"}, "Error handler should receive the lost event");
  anch::ut::assertThat(state->sent == std::vector<std::string>{"first", "second"}, "Unexpected sent events");
  anch::ut::assertThat(state->sessions == 2, "Session should be created again after a fatal error ; {} sessions",
		       state->sessions);

  // Error which is not fatal (unsupported option): every event fails, the session is kept
  std::shared_ptr<Connection> connection = MemoryBroker().connect();
  EventPublisher<std::string, Text> invalid(connection, Queue{"orders"}, EventPublisherOptions{.send = {.priority = 10}});
  invalid.onError([&failed](const Event<std::string>& event, std::exception_ptr) { failed.push_back(event.body); });
  invalid.handle(Event<std::string>{{}, "invalid"});
  invalid.handle(Event<std::string>{{}, "invalid again"});
  anch::ut::assertThat(failed.size() == 3, "Invalid priority should fail ; {} failures", failed.size());

  // Closed connection: the session can not be created
  connection->close();
  EventPublisher<std::string, Text> closed(connection, Queue{"orders"});
  closed.onError([&failed](const Event<std::string>& event, std::exception_ptr) { failed.push_back(event.body); });
  closed.handle(Event<std::string>{{}, "closed"});
  anch::ut::assertThat(failed.size() == 4 && failed[3] == "closed", "Closed connection should fail");
}

void
testThreads() {
  MemoryBroker broker;
  std::shared_ptr<Connection> connection = broker.connect();
  const Queue queue{"orders"};
  Observable<std::string> source;
  EventPublisher<std::string, Text> publisher(connection, queue, source);
  std::vector<std::jthread> threads;
  for(int t = 0 ; t < 4 ; ++t) {
    threads.emplace_back([&source, t]() {
      for(int i = 0 ; i < 50 ; ++i) {
	source.notifyObservers(std::to_string(t) + '-' + std::to_string(i));
      }
    });
  }
  threads.clear();
  Observable<std::string> received;
  Recorder recorder;
  received.addObserver(recorder);
  EventSubscriber<std::string, Text> subscriber(connection, queue, received,
						ListenerOptions{.threads = 2, .pollTimeout = 50ms});
  subscriber.start();
  std::vector<Event<std::string>> events = recorder.wait(200);
  subscriber.stop();
  anch::ut::assertThat(events.size() == 200, "200 events expected ; found {}", events.size());
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH messaging events adapter tests")
    .description("Test AnCH messaging adapter of anch-events with the memory provider")
    .add("msg-events-bus-to-observable", testBusToObservable)
    .add("msg-events-observable-to-bus", testObservableToBus)
    .add("msg-events-loop", testLoop)
    .add("msg-events-invalid-body", testInvalidBody)
    .add("msg-events-send-error", testSendError)
    .add("msg-events-threads", testThreads)
    ;
}

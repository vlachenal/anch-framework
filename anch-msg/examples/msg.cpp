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
#include <chrono>
#include <iostream>
#include <memory>
#include <optional>
#include <string>

//! [memory]
#include "msg/connection.hpp"
#include "msg/memoryBroker.hpp"
#include "codec/text.hpp"

bool
memoryExample() {
  using namespace std::chrono_literals;
  anch::msg::MemoryBroker broker;                                          // queues and topics of the process
  std::shared_ptr<anch::msg::Connection> connection = broker.connect();  // shared by threads
  std::unique_ptr<anch::msg::Session> session = connection->session();  // one session per thread

  // Send a value serialized by a codec
  session->send<anch::codec::Text>(anch::msg::Queue{"greetings"}, std::string("hello"));

  // Receive it
  std::unique_ptr<anch::msg::Receiver> receiver = session->receiver(anch::msg::Queue{"greetings"});
  std::optional<anch::msg::Delivery> delivery = receiver->receive(1s);   // nothing after 1 s
  std::string text;
  delivery->message().body<anch::codec::Text>(text);                    // checks the content type
  std::cout << text << " (" << delivery->message().getContentType().toString() << ")" << std::endl;
  return text == "hello";
}
//! [memory]

//! [acknowledge]
bool
acknowledgeExample() {
  using namespace std::chrono_literals;
  anch::msg::MemoryBroker broker;
  std::unique_ptr<anch::msg::Session> session = broker.connect()->session(anch::msg::Acknowledge::CLIENT);
  session->send<anch::codec::Text>(anch::msg::Queue{"orders"}, std::string("order 1"));
  std::unique_ptr<anch::msg::Receiver> receiver = session->receiver(anch::msg::Queue{"orders"});

  std::optional<anch::msg::Delivery> delivery = receiver->receive(1s);
  delivery->reject(true);                                  // processing failed: delivered again
  delivery = receiver->receive(1s);
  uint32_t count = delivery->deliveryCount();              // 2
  delivery->acknowledge();                                 // processed: removed from the queue
  return count == 2 && !receiver->receiveNoWait();
}
//! [acknowledge]

//! [listener]
#include "msg/listener.hpp"

#include <atomic>
#include <thread>

bool
listenerExample() {
  using namespace std::chrono_literals;
  anch::msg::MemoryBroker broker;
  std::shared_ptr<anch::msg::Connection> connection = broker.connect();
  std::atomic<int> received = 0;

  // Two threads process the messages of a shared subscription: acknowledged when the handler returns, delivered
  // again when it raises an exception
  anch::msg::Subscription workers{anch::msg::Topic{"events"}, "workers", true};
  anch::msg::Listener listener(connection, workers, [&received](const anch::msg::Message& message) {
    std::string event;
    message.body<anch::codec::Text>(event);
    ++received;
  }, anch::msg::ListenerOptions{.threads = 2});
  listener.start();

  std::unique_ptr<anch::msg::Session> session = connection->session();
  while(received < 3) {                                    // subscription is created by the listener threads
    session->send<anch::codec::Text>(anch::msg::Topic{"events"}, std::string("event"));
    std::this_thread::sleep_for(10ms);
  }
  listener.stop();                                         // finishes the messages being processed
  return received >= 3;
}
//! [listener]

//! [factory]
#include "msg/connectionFactory.hpp"

bool
factoryExample() {
  using namespace std::chrono_literals;
  // Usually read from the anch::msg.<name> sections of the configuration: ConnectionFactory::fromConfiguration()
  anch::msg::ConnectionFactory factory;
  factory.add(anch::msg::ConnectionConfiguration{"events", "memory", {{"broker", "application"}}});
  // With RabbitMQ: {"events", "RabbitMQ", {{"url", "amqp://guest:guest@localhost:5672/"}}}

  std::shared_ptr<anch::msg::Connection> producer = factory.connect("events");
  std::shared_ptr<anch::msg::Connection> consumer = factory.connect("events");   // same broker
  std::unique_ptr<anch::msg::Session> receiving = consumer->session();
  std::unique_ptr<anch::msg::Receiver> receiver = receiving->receiver(anch::msg::Queue{"events"});
  producer->session()->send<anch::codec::Text>(anch::msg::Queue{"events"}, std::string("started"));
  return receiver->receive(1s).has_value();
}
//! [factory]

//! [events]
#include "msg/events.hpp"

#include "events/observer.hpp"

#include <future>

bool
eventsExample() {
  using namespace std::chrono_literals;
  anch::msg::MemoryBroker broker;   // RabbitMQ to send events to other processes
  std::shared_ptr<anch::msg::Connection> connection = broker.connect();
  const anch::msg::Queue queue{"notifications"};

  // Events of the application bus are sent to the queue
  anch::msg::EventPublisher<std::string, anch::codec::Text> publisher(
    connection, queue, anch::events::EventBus<std::string>::getInstance());

  // Messages of the queue are given to the observers of an observable (in another process)
  anch::events::Observable<std::string> received;
  struct Printer: anch::events::Observer<std::string> {
    std::promise<std::string> body;
    void handle(const anch::events::Event<std::string>& event) noexcept override {
      body.set_value(event.body + " (" + event.headers.at("user") + ")");
    }
  } printer;
  received.addObserver(printer);
  anch::msg::EventSubscriber<std::string, anch::codec::Text> subscriber(connection, queue, received);
  subscriber.start();

  anch::events::EventBus<std::string>::FireEvent(std::string("welcome"), {{"user", "alice"}});
  std::future<std::string> body = printer.body.get_future();
  return body.wait_for(5s) == std::future_status::ready && body.get() == "welcome (alice)";
}
//! [events]

int
main() {
  bool ok = memoryExample();
  ok = factoryExample() && ok;
  ok = eventsExample() && ok;
  ok = acknowledgeExample() && ok;
  ok = listenerExample() && ok;
  return ok ? 0 : 1;
}

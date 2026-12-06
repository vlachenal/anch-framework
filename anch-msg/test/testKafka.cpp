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
#include "msg/connectionFactory.hpp"
#include "msg/listener.hpp"
#include "msg/msgException.hpp"
#include "codec/text.hpp"

#include "ut/assert.hpp"
#include "ut/unit.hpp"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <set>
#include <thread>

using anch::msg::Acknowledge;
using anch::msg::Capability;
using anch::msg::Connection;
using anch::msg::ConnectionConfiguration;
using anch::msg::ConnectionFactory;
using anch::msg::Delivery;
using anch::msg::Listener;
using anch::msg::ListenerOptions;
using anch::msg::Message;
using anch::msg::MsgException;
using anch::msg::Queue;
using anch::msg::Receiver;
using anch::msg::SendOptions;
using anch::msg::Session;
using anch::msg::Subscription;
using anch::msg::Topic;
using anch::codec::Text;
using namespace std::chrono_literals;

// Integration tests of the Kafka driver with a running broker: ANCH_TEST_KAFKA_URL (kafka://localhost:9092 by
// default) and ANCH_TEST_KAFKA_QUEUES (consumer-group or share). Each test process uses its own topics (random
// prefix): the broker keeps them.

namespace {

  /*! Names prefix of this process */
  const std::string PREFIX = "anch-test-" + std::string(anch::UUID::random()).substr(0, 8) + '.';

  /*!
   * Environment variable or default value
   *
   * \param name the variable name
   * \param defaultValue the default value
   *
   * \return the value
   */
  std::string
  env(const char* name, const char* defaultValue) {
    const char* value = std::getenv(name);
    return (value == NULL) ? defaultValue : value;
  }

  /*! How queues are read */
  const std::string QUEUES = env("ANCH_TEST_KAFKA_QUEUES", "consumer-group");

  /*! \c true with share groups */
  const bool SHARE = (QUEUES == "share");

  /*!
   * Unique name
   *
   * \param name the name
   *
   * \return the name with the process prefix
   */
  std::string
  name(std::string_view name) {
    return PREFIX + std::string(name);
  }

  /*!
   * Connection configuration
   *
   * \param parameters parameters added to the default ones
   *
   * \return the configuration
   */
  ConnectionConfiguration
  configuration(std::initializer_list<std::pair<const std::string, std::string>> parameters = {}) {
    ConnectionConfiguration config{"kafka", "kafka", {
	{"url", env("ANCH_TEST_KAFKA_URL", "kafka://localhost:9092")},
	{"queues", QUEUES},
	{"dead-letter-topic", name("dead-letter")}
      }};
    for(const auto& [key, value] : parameters) {
      config.parameters.insert_or_assign(key, value);
    }
    return config;
  }

  /*!
   * Connect to the broker with the driver library (dlopen)
   *
   * \param parameters parameters added to the default ones
   *
   * \return the connection
   */
  std::shared_ptr<Connection>
  connect(std::initializer_list<std::pair<const std::string, std::string>> parameters = {}) {
    return ConnectionFactory::connect(configuration(parameters));
  }

  /*!
   * Read a text body
   *
   * \param message the message
   *
   * \return the body
   */
  std::string
  text(const Message& message) {
    std::string value;
    message.body<Text>(value);
    return value;
  }

  /*!
   * Receive a message from a receiver which has to have one (the group assignment takes some time)
   *
   * \param receiver the receiver
   *
   * \return the delivery
   */
  Delivery
  expect(Receiver& receiver) {
    std::optional<Delivery> delivery = receiver.receive(15s);
    anch::ut::assertThat(delivery.has_value(), "No message received from {}",
			 anch::msg::toString(receiver.getSource()));
    return std::move(*delivery);
  }

  /*!
   * Check that a receiver has no message
   *
   * \param receiver the receiver
   */
  void
  expectNone(Receiver& receiver) {
    std::optional<Delivery> delivery = receiver.receive(500ms);
    anch::ut::assertThat(!delivery.has_value(), "Unexpected message '{}' from {}",
			 delivery ? delivery->message().getBody() : std::string(),
			 anch::msg::toString(receiver.getSource()));
  }

  /*!
   * Expect a messaging exception
   *
   * \param function the function which has to raise it
   * \param what what is tested
   */
  template<typename F>
  void
  expectError(F function, std::string_view what) {
    bool raised = false;
    try {
      function();
    } catch(const MsgException&) {
      raised = true;
    }
    anch::ut::assertThat(raised, "{} should raise an exception", what);
  }

  /*!
   * Receive messages from receivers until a count is reached
   *
   * \param receivers the receivers
   * \param count the expected count
   *
   * \return the bodies received by each receiver
   */
  std::vector<std::vector<std::string>>
  collect(const std::vector<Receiver*>& receivers, std::size_t count) {
    std::vector<std::vector<std::string>> res(receivers.size());
    std::size_t received = 0;
    const auto deadline = std::chrono::steady_clock::now() + 20s;
    while(received < count && std::chrono::steady_clock::now() < deadline) {
      for(std::size_t i = 0 ; i < receivers.size() ; ++i) {
	if(std::optional<Delivery> delivery = receivers[i]->receive(200ms)) {
	  res[i].push_back(text(delivery->message()));
	  ++received;
	}
      }
    }
    return res;
  }

  /*!
   * Find a message in the dead letter topic
   *
   * \param connection the connection
   * \param body the message body
   *
   * \return \c true when found
   */
  bool
  deadLetter(Connection& connection, std::string_view body) {
    std::unique_ptr<Session> session = connection.session();
    std::unique_ptr<Receiver> receiver = session->receiver(Queue{name("dead-letter")});
    const auto deadline = std::chrono::steady_clock::now() + 20s;
    while(std::chrono::steady_clock::now() < deadline) {
      std::optional<Delivery> delivery = receiver->receive(200ms);
      if(delivery && delivery->message().getBody() == body) {
	anch::ut::assertThat(delivery->message().getProperties().empty(), "Dead letter headers are not properties");
	return true;
      }
    }
    return false;
  }

}

void
testConnect() {
  std::shared_ptr<Connection> connection = connect();
  anch::ut::assertThat(connection->valid(), "Connection should be valid");
  const anch::msg::Capabilities& caps = connection->capabilities();
  anch::ut::assertThat(caps.has(Capability::EXPIRATION) && caps.has(Capability::DEAD_LETTER),
		       "Kafka driver emulates expiration and dead letter");
  anch::ut::assertThat(!caps.has(Capability::TRANSACTIONS) && !caps.has(Capability::PRIORITY)
		       && !caps.has(Capability::DELAY), "Kafka driver has no transaction, priority nor delay");
  anch::ut::assertThat(caps.has(Capability::DELIVERY_COUNT) == SHARE, "Delivery count with share groups only");
  expectError([]() { connect({{"url", "kafka://localhost:1"}}); }, "Connection to a closed port");
  expectError([]() { connect({{"url", "amqp://localhost:9092"}}); }, "Other scheme");
  expectError([]() { connect({{"queues", "unknown"}}); }, "Unknown queues mode");
  expectError([]() { connect({{"kafka.unknown.property", "x"}}); }, "Unknown librdkafka property");
  expectError([&connection]() { connection->transactedSession(); }, "Transacted session");

  std::unique_ptr<Session> session = connection->session();
  expectError([&session]() {
    session->send<Text>(Queue{name("refused")}, std::string("x"), SendOptions{.priority = 1});
  }, "Priority");
  expectError([&session]() {
    Message message = Message::of<Text>(std::string("x"));
    message.setProperty("x-anch-id", "other");
    session->send(Queue{name("reserved")}, message);
  }, "Reserved property name");
  expectError([&session]() { session->receiver(Subscription{Topic{name("single")}, "single"}); },
	      "Durable subscription which is not shared");

  std::shared_ptr<Connection> existing = connect({{"create-topics", "false"}});
  std::unique_ptr<Session> other = existing->session();
  expectError([&other]() { other->send<Text>(Queue{name("missing")}, std::string("x")); }, "Missing topic");
}

void
testQueue() {
  std::shared_ptr<Connection> connection = connect();
  std::unique_ptr<Session> session = connection->session();
  const Queue queue{name("queue")};
  Message message = Message::of<Text>(std::string("first"));
  message.setProperty("type-name", "greeting");
  message.setProperty("multi:line", "a\nb");
  message.setCorrelationId("request-1");
  message.setReplyTo(Topic{name("replies")});
  message.setGroupKey("customer-1");
  session->send(queue, message);
  Message second = Message::of<Text>(std::string("second"));
  second.setGroupKey("customer-1");
  session->send(queue, second);

  // Messages sent before the first receiver are kept
  std::unique_ptr<Receiver> receiver = session->receiver(queue);
  Delivery first = expect(*receiver);
  const Message& received = first.message();
  anch::ut::assertThat(text(received) == "first", "Unexpected body {}", received.getBody());
  anch::ut::assertThat(received.getId() == message.getId(), "Identifier should be kept");
  anch::ut::assertThat(received.getTimestamp() == message.getTimestamp(), "Timestamp should be kept");
  anch::ut::assertThat(received.getContentType() == message.getContentType(), "Content type should be kept: {}",
		       received.getContentType().toString());
  anch::ut::assertThat(received.getProperty("type-name") == "greeting", "Property should be kept");
  anch::ut::assertThat(received.getProperty("multi:line") == "a\nb", "Property with new line should be kept");
  anch::ut::assertThat(received.getCorrelationId() == "request-1", "Correlation identifier should be kept");
  anch::ut::assertThat(received.getReplyTo() == std::optional<anch::msg::Destination>(Topic{name("replies")}),
		       "Reply destination should be kept");
  anch::ut::assertThat(received.getGroupKey() == "customer-1", "Group key should be kept");
  anch::ut::assertThat(received.getProperties().size() == 2, "Unexpected properties count {}",
		       received.getProperties().size());
  anch::ut::assertThat(first.deliveryCount() == 1, "Unexpected delivery count {}", first.deliveryCount());
  anch::ut::assertThat(text(expect(*receiver).message()) == "second", "Messages with the same key keep their order");
  expectNone(*receiver);
}

void
testCompeting() {
  std::shared_ptr<Connection> connection = connect({{"partitions", "2"}});
  std::unique_ptr<Session> first = connection->session();
  std::unique_ptr<Session> second = connection->session();
  const Queue queue{name("jobs")};
  std::unique_ptr<Receiver> firstReceiver = first->receiver(queue);
  std::unique_ptr<Receiver> secondReceiver = second->receiver(queue);
  for(int i = 0 ; i < 8 ; ++i) {
    Message message = Message::of<Text>(std::to_string(i));
    message.setGroupKey("key-" + std::to_string(i));
    first->send(queue, message);
  }
  std::vector<std::vector<std::string>> received = collect({firstReceiver.get(), secondReceiver.get()}, 8);
  std::set<std::string> all(received[0].begin(), received[0].end());
  all.insert(received[1].begin(), received[1].end());
  anch::ut::assertThat(all.size() == 8 && received[0].size() + received[1].size() == 8,
		       "Each message should be received once ; found {} + {} messages", received[0].size(),
		       received[1].size());
  expectNone(*firstReceiver);
  expectNone(*secondReceiver);
}

void
testTopic() {
  std::shared_ptr<Connection> connection = connect();
  std::unique_ptr<Session> session = connection->session();
  const Topic topic{name("events")};
  const Subscription audit{topic, "audit", true};
  session->send<Text>(topic, std::string("before"));
  std::unique_ptr<Receiver> first = session->receiver(Subscription{topic});
  std::unique_ptr<Receiver> second = session->receiver(Subscription{topic});
  std::unique_ptr<Receiver> durable = session->receiver(audit);
  // Sent before the receivers assignment, after their creation
  session->send<Text>(topic, std::string("event"));
  anch::ut::assertThat(text(expect(*first).message()) == "event", "First subscriber should receive event");
  anch::ut::assertThat(text(expect(*second).message()) == "event", "Second subscriber should receive event");
  anch::ut::assertThat(text(expect(*durable).message()) == "event", "Durable subscriber should receive event");
  expectNone(*first);

  // Durable subscription keeps messages while it has no receiver, also for another session
  durable->close();
  session->send<Text>(topic, std::string("kept"));
  std::unique_ptr<Session> other = connection->session();
  durable = other->receiver(audit);
  anch::ut::assertThat(text(expect(*durable).message()) == "kept", "Durable subscription should keep message");
  durable->close();
  session->unsubscribe(audit);
  session->send<Text>(topic, std::string("dropped"));
  durable = session->receiver(audit);
  session->send<Text>(topic, std::string("new"));
  anch::ut::assertThat(text(expect(*durable).message()) == "new", "New subscription starts at its creation");
  durable->close();
  session->unsubscribe(audit);
}

void
testShared() {
  std::shared_ptr<Connection> connection = connect({{"partitions", "2"}});
  std::unique_ptr<Session> first = connection->session();
  std::unique_ptr<Session> second = connection->session();
  const Topic topic{name("tasks")};
  const Subscription workers{topic, "workers", true};
  std::unique_ptr<Receiver> firstReceiver = first->receiver(workers);
  std::unique_ptr<Receiver> secondReceiver = second->receiver(workers);
  for(int i = 0 ; i < 8 ; ++i) {
    Message message = Message::of<Text>(std::to_string(i));
    message.setGroupKey("key-" + std::to_string(i));
    first->send(topic, message);
  }
  std::vector<std::vector<std::string>> received = collect({firstReceiver.get(), secondReceiver.get()}, 8);
  anch::ut::assertThat(received[0].size() + received[1].size() == 8, "Each message should be received once ; found {}",
		       received[0].size() + received[1].size());
  firstReceiver->close();
  secondReceiver->close();
  first->unsubscribe(workers);
}

void
testAcknowledge() {
  std::shared_ptr<Connection> connection = connect();
  std::unique_ptr<Session> session = connection->session(Acknowledge::CLIENT);
  const Queue queue{name("acknowledged")};
  session->send<Text>(queue, std::string("message"));
  std::unique_ptr<Receiver> receiver = session->receiver(queue);
  Delivery delivery = expect(*receiver);
  anch::ut::assertThat(!delivery.isSettled(), "CLIENT mode should not acknowledge at reception");

  // Not acknowledged: delivered again when receiver is closed (delivery count: broker with share groups only)
  receiver->close();
  receiver = session->receiver(queue);
  delivery = expect(*receiver);
  const uint32_t closed = SHARE ? 2 : 1;
  anch::ut::assertThat(delivery.deliveryCount() == closed, "Unexpected delivery count {}", delivery.deliveryCount());

  // Rejected with new delivery
  delivery.reject(true);
  delivery = expect(*receiver);
  anch::ut::assertThat(delivery.deliveryCount() == closed + 1, "Unexpected delivery count {}",
		       delivery.deliveryCount());
  anch::ut::assertThat(text(delivery.message()) == "message", "Unexpected message {}", text(delivery.message()));

  // Rejected without new delivery: dead letter topic
  delivery.reject(false);
  expectNone(*receiver);
  receiver->close();
  anch::ut::assertThat(deadLetter(*connection, "message"), "Rejected message should be in the dead letter topic");
}

void
testRequeueOrder() {
  std::shared_ptr<Connection> connection = connect();
  std::unique_ptr<Session> session = connection->session(Acknowledge::CLIENT);
  const Queue queue{name("ordered")};
  for(std::string body : {"a", "b", "c"}) {
    session->send<Text>(queue, body);
  }
  std::unique_ptr<Receiver> receiver = session->receiver(queue);
  Delivery a = expect(*receiver);
  if(!SHARE) {
    Delivery b = expect(*receiver);
    Delivery c = expect(*receiver);
    anch::ut::assertThat(text(c.message()) == "c", "Unexpected message {}", text(c.message()));
    a.acknowledge();
    // Partition read again from b: c is delivered again too, its pending delivery is obsolete
    b.reject(true);
    c.acknowledge();
    for(std::string body : {"b", "c"}) {
      Delivery again = expect(*receiver);
      anch::ut::assertThat(text(again.message()) == body && again.deliveryCount() == 2,
			   "Expected {} (2) ; found {} ({})", body, text(again.message()), again.deliveryCount());
      again.acknowledge();
    }
  } else {
    // Messages read from the broker have to be acknowledged before reading new ones: b is delivered again alone
    a.acknowledge();
    Delivery b = expect(*receiver);
    b.reject(true);
    std::set<std::string> rest;
    while(rest.size() < 2) {
      Delivery next = expect(*receiver);
      rest.insert(text(next.message()));
      if(text(next.message()) == "b") {
	anch::ut::assertThat(next.deliveryCount() == 2, "Unexpected delivery count {}", next.deliveryCount());
      }
      next.acknowledge();
    }
  }
  expectNone(*receiver);
}

void
testExpiration() {
  std::shared_ptr<Connection> connection = connect();
  std::unique_ptr<Session> session = connection->session();
  const Queue queue{name("expiring")};
  session->send<Text>(queue, std::string("expired"), SendOptions{.timeToLive = 1ms});
  session->send<Text>(queue, std::string("alive"), SendOptions{.timeToLive = 1h});
  session->send<Text>(queue, std::string("normal"));
  std::this_thread::sleep_for(50ms);
  std::unique_ptr<Receiver> receiver = session->receiver(queue);
  for(std::string body : {"alive", "normal"}) {
    const std::string found = text(expect(*receiver).message());
    anch::ut::assertThat(found == body, "Expected {} ; found {}", body, found);
  }
  expectNone(*receiver);
}

void
testListener() {
  std::shared_ptr<Connection> connection = connect();
  std::atomic<uint32_t> calls = 0;
  std::atomic<uint32_t> failures = 0;
  std::atomic<bool> processed = false;
  Listener retried(connection, Queue{name("retried")}, [&calls, &processed](const Message& message) {
    if(++calls < 3) {
      throw std::runtime_error("temporary failure");
    }
    processed = (text(message) == "retry");
  }, ListenerOptions{.threads = 2, .pollTimeout = 100ms});
  const std::string body = "failing " + name("failing");
  Listener failing(connection, Queue{name("failing")}, [&failures](const Message&) {
    ++failures;
    throw std::runtime_error("permanent failure");
  }, ListenerOptions{.maxDeliveries = 3, .pollTimeout = 100ms});
  retried.start();
  failing.start();
  std::unique_ptr<Session> session = connection->session();
  session->send<Text>(Queue{name("retried")}, std::string("retry"));
  session->send<Text>(Queue{name("failing")}, body);
  const bool dead = deadLetter(*connection, body);
  const auto deadline = std::chrono::steady_clock::now() + 20s;
  while(!processed && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(10ms);
  }
  retried.stop();
  failing.stop();
  anch::ut::assertThat(processed, "Message should be processed at third delivery ; {} calls", calls.load());
  anch::ut::assertThat(calls == 3, "Unexpected handler calls {}", calls.load());
  anch::ut::assertThat(dead, "Failing message should be in the dead letter topic");
  anch::ut::assertThat(failures == 3, "Failing message should be delivered 3 times ; found {}", failures.load());
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH messaging Kafka tests")
    .description("Test AnCH messaging Kafka driver with a running broker")
    .add("msg-kafka-connect", testConnect)
    .add("msg-kafka-queue", testQueue)
    .add("msg-kafka-competing", testCompeting)
    .add("msg-kafka-topic", testTopic)
    .add("msg-kafka-shared", testShared)
    .add("msg-kafka-acknowledge", testAcknowledge)
    .add("msg-kafka-requeue-order", testRequeueOrder)
    .add("msg-kafka-expiration", testExpiration)
    .add("msg-kafka-listener", testListener)
    ;
}

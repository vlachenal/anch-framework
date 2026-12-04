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
#include "msg/connection.hpp"
#include "msg/listener.hpp"
#include "msg/memoryBroker.hpp"
#include "codec/text.hpp"

#include "ut/assert.hpp"
#include "ut/unit.hpp"

#include <atomic>
#include <chrono>
#include <set>
#include <thread>

using anch::msg::Acknowledge;
using anch::msg::Delivery;
using anch::msg::Listener;
using anch::msg::ListenerOptions;
using anch::msg::MemoryBroker;
using anch::msg::Message;
using anch::msg::MsgException;
using anch::msg::Queue;
using anch::msg::Receiver;
using anch::msg::SendOptions;
using anch::msg::Session;
using anch::msg::Subscription;
using anch::msg::Topic;
using anch::codec::MediaType;
using anch::codec::Text;
using namespace std::chrono_literals;


namespace {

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
   * Receive a text message from a receiver which has to have one
   *
   * \param receiver the receiver
   *
   * \return the delivery
   */
  Delivery
  expect(Receiver& receiver) {
    std::optional<Delivery> delivery = receiver.receive(1s);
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
    std::optional<Delivery> delivery = receiver.receiveNoWait();
    anch::ut::assertThat(!delivery.has_value(), "Unexpected message '{}' from {}",
			 delivery ? text(delivery->message()) : std::string(),
			 anch::msg::toString(receiver.getSource()));
  }

  /*!
   * Wait for a condition
   *
   * \param predicate the condition
   *
   * \return \c true when the condition is true before 5 seconds
   */
  template<typename P>
  bool
  waitFor(P predicate) {
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while(!predicate()) {
      if(std::chrono::steady_clock::now() > deadline) {
	return false;
      }
      std::this_thread::sleep_for(5ms);
    }
    return true;
  }

  /*!
   * Expect an exception
   *
   * \tparam E the exception type
   *
   * \param function the function which has to raise it
   * \param what what is tested
   */
  template<typename E, typename F>
  void
  expectThrow(F function, std::string_view what) {
    bool raised = false;
    try {
      function();
    } catch(const E&) {
      raised = true;
    }
    anch::ut::assertThat(raised, "{} should raise an exception", what);
  }

}

void
testMessageCodec() {
  Message message = Message::of<Text>(std::string("hello"));
  anch::ut::assertThat(message.getContentType().essence() == "text/plain", "Unexpected content type {}",
		       message.getContentType().toString());
  anch::ut::assertThat(message.getBody() == "hello", "Unexpected body {}", message.getBody());
  anch::ut::assertThat(text(message) == "hello", "Unexpected text {}", text(message));
  std::string value;
  message.body(value, anch::codec::Codecs<Text>{});
  anch::ut::assertThat(value == "hello", "Unexpected text from codecs list {}", value);
  message.setProperty("type", "greeting");
  anch::ut::assertThat(message.getProperty("type") == "greeting", "Property not found");
  anch::ut::assertThat(!message.getProperty("other"), "Unexpected property");

  Message json(R"({"a":1})", MediaType("application", "json"));
  expectThrow<anch::msg::InvalidBody>([&json]() { std::string val; json.body<Text>(val); },
				      "Reading JSON with text codec");
}

void
testQueue() {
  MemoryBroker broker;
  std::shared_ptr<anch::msg::Connection> connection = broker.connect();
  std::unique_ptr<Session> session = connection->session();
  const Queue queue{"orders"};
  Message first = Message::of<Text>(std::string("1"));
  session->send(queue, first);
  anch::ut::assertThat(first.getId() != anch::UUID(), "Identifier should be set by send");
  anch::ut::assertThat(first.getId().getVersion() == anch::UUID::Version::RANDOM_TIME, "Identifier should be UUID v7");
  session->send<Text>(queue, std::string("2"));
  session->send<Text>(queue, std::string("3"));

  std::unique_ptr<Receiver> receiver = session->receiver(queue);
  Delivery delivery = expect(*receiver);
  anch::ut::assertThat(delivery.message().getId() == first.getId(), "Unexpected message identifier");
  anch::ut::assertThat(delivery.isSettled(), "AUTO mode should acknowledge at reception");
  anch::ut::assertThat(delivery.deliveryCount() == 1, "Unexpected delivery count {}", delivery.deliveryCount());
  anch::ut::assertThat(text(expect(*receiver).message()) == "2", "Messages should be received in order");
  anch::ut::assertThat(text(expect(*receiver).message()) == "3", "Messages should be received in order");
  expectNone(*receiver);
}

void
testQueueCompeting() {
  MemoryBroker broker;
  std::shared_ptr<anch::msg::Connection> connection = broker.connect();
  std::unique_ptr<Session> session = connection->session();
  const Queue queue{"jobs"};
  std::unique_ptr<Receiver> first = session->receiver(queue);
  std::unique_ptr<Receiver> second = session->receiver(queue);
  for(int i = 0 ; i < 4 ; ++i) {
    session->send<Text>(queue, std::to_string(i));
  }
  std::set<std::string> received;
  for(int i = 0 ; i < 2 ; ++i) {
    received.insert(text(expect(*first).message()));
    received.insert(text(expect(*second).message()));
  }
  anch::ut::assertThat(received.size() == 4, "Each message should be received once ; found {} messages",
		       received.size());
  expectNone(*first);
  expectNone(*second);
}

void
testReceiveTimeout() {
  MemoryBroker broker;
  std::unique_ptr<Session> session = broker.connect()->session();
  std::unique_ptr<Receiver> receiver = session->receiver(Queue{"empty"});
  const auto start = std::chrono::steady_clock::now();
  std::optional<Delivery> delivery = receiver->receive(50ms);
  const auto elapsed = std::chrono::steady_clock::now() - start;
  anch::ut::assertThat(!delivery, "Unexpected message");
  anch::ut::assertThat(elapsed >= 50ms, "Receive returned after {} ms",
		       std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count());

  // Message sent by another thread while waiting
  std::shared_ptr<anch::msg::Connection> connection = broker.connect();
  std::jthread sender([connection]() {
    std::this_thread::sleep_for(20ms);
    connection->session()->send<Text>(Queue{"empty"}, std::string("late"));
  });
  anch::ut::assertThat(text(expect(*receiver).message()) == "late", "Message from other thread not received");
}

void
testTopicTemporary() {
  MemoryBroker broker;
  std::unique_ptr<Session> session = broker.connect()->session();
  const Topic topic{"events"};
  session->send<Text>(topic, std::string("lost"));
  std::unique_ptr<Receiver> first = session->receiver(Subscription{topic});
  std::unique_ptr<Receiver> second = session->receiver(Subscription{topic});
  session->send<Text>(topic, std::string("event"));
  anch::ut::assertThat(text(expect(*first).message()) == "event", "First subscriber should receive event");
  anch::ut::assertThat(text(expect(*second).message()) == "event", "Second subscriber should receive event");
  expectNone(*first);
  expectNone(*second);

  // Temporary subscription ends with its receiver
  first->close();
  session->send<Text>(topic, std::string("next"));
  std::unique_ptr<Receiver> third = session->receiver(Subscription{topic});
  expectNone(*third);
  anch::ut::assertThat(text(expect(*second).message()) == "next", "Second subscriber should receive next");
}

void
testTopicDurable() {
  MemoryBroker broker;
  std::unique_ptr<Session> session = broker.connect()->session();
  const Subscription audit{Topic{"events"}, "audit"};
  std::unique_ptr<Receiver> receiver = session->receiver(audit);
  expectThrow<MsgException>([&session, &audit]() { session->receiver(audit); },
			    "Second receiver of a subscription which is not shared");
  expectThrow<MsgException>([&session, &audit]() { session->unsubscribe(audit); },
			    "Deleting a subscription with receiver");
  receiver->close();

  // Messages are kept while the subscription has no receiver
  session->send<Text>(Topic{"events"}, std::string("kept"));
  receiver = session->receiver(audit);
  anch::ut::assertThat(text(expect(*receiver).message()) == "kept", "Durable subscription should keep message");
  receiver->close();

  session->unsubscribe(audit);
  session->send<Text>(Topic{"events"}, std::string("dropped"));
  receiver = session->receiver(audit);
  expectNone(*receiver);
}

void
testTopicShared() {
  MemoryBroker broker;
  std::unique_ptr<Session> session = broker.connect()->session();
  const Subscription workers{Topic{"tasks"}, "workers", true};
  std::unique_ptr<Receiver> first = session->receiver(workers);
  std::unique_ptr<Receiver> second = session->receiver(workers);
  std::unique_ptr<Receiver> other = session->receiver(Subscription{Topic{"tasks"}});
  session->send<Text>(Topic{"tasks"}, std::string("a"));
  session->send<Text>(Topic{"tasks"}, std::string("b"));
  std::set<std::string> received{text(expect(*first).message()), text(expect(*second).message())};
  anch::ut::assertThat(received == std::set<std::string>{"a", "b"}, "Shared subscription should share messages");
  expectNone(*first);
  expectNone(*second);
  anch::ut::assertThat(text(expect(*other).message()) == "a", "Other subscription should receive a");
  anch::ut::assertThat(text(expect(*other).message()) == "b", "Other subscription should receive b");
  expectThrow<MsgException>([&session]() { session->receiver(Subscription{Topic{"tasks"}, "workers"}); },
			    "Receiver of a shared subscription which is not shared");
}

void
testClientAcknowledge() {
  MemoryBroker broker;
  std::shared_ptr<anch::msg::Connection> connection = broker.connect();
  std::unique_ptr<Session> session = connection->session(Acknowledge::CLIENT);
  const Queue queue{"client"};
  session->send<Text>(queue, std::string("first"));
  session->send<Text>(queue, std::string("second"));
  std::unique_ptr<Receiver> receiver = session->receiver(queue);
  Delivery first = expect(*receiver);
  Delivery second = expect(*receiver);
  anch::ut::assertThat(!first.isSettled(), "CLIENT mode should not acknowledge at reception");
  second.acknowledge();
  anch::ut::assertThat(second.isSettled(), "Acknowledged delivery should be settled");
  expectThrow<MsgException>([&second]() { second.acknowledge(); }, "Second acknowledgement");

  // Not acknowledged: delivered again when receiver is closed
  receiver->close();
  receiver = session->receiver(queue);
  Delivery again = expect(*receiver);
  anch::ut::assertThat(text(again.message()) == "first", "Unexpected message {}", text(again.message()));
  anch::ut::assertThat(again.deliveryCount() == 2, "Unexpected delivery count {}", again.deliveryCount());
  again.acknowledge();
  expectNone(*receiver);
}

void
testReject() {
  MemoryBroker broker;
  std::unique_ptr<Session> session = broker.connect()->session(Acknowledge::CLIENT);
  const Queue queue{"rejected"};
  session->send<Text>(queue, std::string("message"));
  std::unique_ptr<Receiver> receiver = session->receiver(queue);
  expect(*receiver).reject(true);
  Delivery again = expect(*receiver);
  anch::ut::assertThat(again.deliveryCount() == 2, "Unexpected delivery count {}", again.deliveryCount());
  again.reject(false);
  expectNone(*receiver);

  std::unique_ptr<Receiver> deadLetters = session->receiver(Queue{std::string(MemoryBroker::DEAD_LETTER_QUEUE)});
  Delivery dead = expect(*deadLetters);
  anch::ut::assertThat(text(dead.message()) == "message", "Unexpected dead letter {}", text(dead.message()));
  anch::ut::assertThat(dead.deliveryCount() == 1, "Dead letter delivery count should start again");
  // Rejected from the dead letter queue: dropped
  dead.reject(false);
  expectNone(*deadLetters);
}

void
testPriority() {
  MemoryBroker broker;
  std::unique_ptr<Session> session = broker.connect()->session();
  const Queue queue{"priorities"};
  session->send<Text>(queue, std::string("low"), SendOptions{.priority = 1});
  session->send<Text>(queue, std::string("normal"));
  session->send<Text>(queue, std::string("high"), SendOptions{.priority = 9});
  std::unique_ptr<Receiver> receiver = session->receiver(queue);
  for(std::string expected : {"high", "normal", "low"}) {
    const std::string found = text(expect(*receiver).message());
    anch::ut::assertThat(found == expected, "Expected {} ; found {}", expected, found);
  }
  expectThrow<std::invalid_argument>([&session, &queue]() {
    session->send<Text>(queue, std::string("invalid"), SendOptions{.priority = 10});
  }, "Priority 10");
}

void
testExpirationAndDelay() {
  MemoryBroker broker;
  std::unique_ptr<Session> session = broker.connect()->session();
  const Queue queue{"timed"};
  session->send<Text>(queue, std::string("expired"), SendOptions{.timeToLive = 1ms});
  session->send<Text>(queue, std::string("delayed"), SendOptions{.delay = 100ms});
  std::this_thread::sleep_for(20ms);
  std::unique_ptr<Receiver> receiver = session->receiver(queue);
  expectNone(*receiver);
  const auto start = std::chrono::steady_clock::now();
  anch::ut::assertThat(text(expect(*receiver).message()) == "delayed", "Delayed message not received");
  anch::ut::assertThat(std::chrono::steady_clock::now() - start >= 50ms, "Delayed message received too early");
}

void
testCapabilities() {
  MemoryBroker broker;
  std::shared_ptr<anch::msg::Connection> connection = broker.connect();
  anch::ut::assertThat(!connection->capabilities().has(anch::msg::Capability::TRANSACTIONS),
		       "Memory provider has no transaction");
  expectThrow<MsgException>([&connection]() { connection->transactedSession(); }, "Transacted session");
  std::unique_ptr<Session> session = connection->session();
  expectThrow<MsgException>([&session]() { session->commit(); }, "Commit without transaction");
  expectThrow<std::invalid_argument>([&session]() { session->receiver(Subscription{Topic{"t"}, "", true}); },
				     "Shared subscription without name");
  session->close();
  expectThrow<MsgException>([&session]() { session->send<Text>(Queue{"q"}, std::string("x")); },
			    "Sending with a closed session");
  connection->close();
  anch::ut::assertThat(!connection->valid(), "Closed connection should not be valid");
  expectThrow<MsgException>([&connection]() { connection->session(); }, "Session of a closed connection");
}

void
testListener() {
  MemoryBroker broker;
  std::shared_ptr<anch::msg::Connection> connection = broker.connect();
  std::mutex mutex;
  std::set<std::string> received;
  Listener listener(connection, Queue{"listened"}, [&mutex, &received](const Message& message) {
    std::lock_guard<std::mutex> lock(mutex);
    received.insert(text(message));
  }, ListenerOptions{.threads = 3, .pollTimeout = 50ms});
  listener.start();
  anch::ut::assertThat(listener.isRunning(), "Listener should be running");
  std::unique_ptr<Session> session = connection->session();
  for(int i = 0 ; i < 100 ; ++i) {
    session->send<Text>(Queue{"listened"}, std::to_string(i));
  }
  const bool done = waitFor([&mutex, &received]() {
    std::lock_guard<std::mutex> lock(mutex);
    return received.size() == 100;
  });
  listener.stop();
  anch::ut::assertThat(done, "Listener should process 100 messages ; found {}", received.size());
  anch::ut::assertThat(!listener.isRunning(), "Listener should be stopped");

  // Stopped: messages stay in the queue
  session->send<Text>(Queue{"listened"}, std::string("after"));
  std::unique_ptr<Receiver> receiver = session->receiver(Queue{"listened"});
  anch::ut::assertThat(text(expect(*receiver).message()) == "after", "Message sent after stop should stay queued");
}

void
testListenerRetry() {
  MemoryBroker broker;
  std::shared_ptr<anch::msg::Connection> connection = broker.connect();
  std::atomic<uint32_t> calls = 0;
  std::atomic<bool> processed = false;
  Listener listener(connection, Queue{"retried"}, [&calls, &processed](const Message& message) {
    if(++calls < 3) {
      throw std::runtime_error("temporary failure");
    }
    processed = (text(message) == "retry");
  }, ListenerOptions{.pollTimeout = 50ms});
  listener.start();
  connection->session()->send<Text>(Queue{"retried"}, std::string("retry"));
  anch::ut::assertThat(waitFor([&processed]() { return processed.load(); }),
		       "Message should be processed at third delivery ; {} calls", calls.load());
  listener.stop();
  anch::ut::assertThat(calls == 3, "Unexpected handler calls {}", calls.load());
}

void
testListenerDeadLetter() {
  MemoryBroker broker;
  std::shared_ptr<anch::msg::Connection> connection = broker.connect();
  std::atomic<uint32_t> failures = 0;
  std::atomic<uint32_t> invalids = 0;
  Listener failing(connection, Queue{"failing"}, [&failures](const Message&) {
    ++failures;
    throw std::runtime_error("permanent failure");
  }, ListenerOptions{.maxDeliveries = 3, .pollTimeout = 50ms});
  Listener invalid(connection, Queue{"invalid"}, [&invalids](const Message& message) {
    ++invalids;
    text(message);
  }, ListenerOptions{.pollTimeout = 50ms});
  failing.start();
  invalid.start();
  std::unique_ptr<Session> session = connection->session();
  session->send<Text>(Queue{"failing"}, std::string("failing"));
  Message json(R"({"a":1})", MediaType("application", "json"));
  session->send(Queue{"invalid"}, json);

  std::unique_ptr<Receiver> deadLetters = session->receiver(Queue{std::string(MemoryBroker::DEAD_LETTER_QUEUE)});
  std::set<std::string> dead;
  for(int i = 0 ; i < 2 ; ++i) {
    dead.insert(expect(*deadLetters).message().getBody());
  }
  failing.stop();
  invalid.stop();
  anch::ut::assertThat(dead == std::set<std::string>{"failing", R"({"a":1})"}, "Unexpected dead letters");
  anch::ut::assertThat(failures == 3, "Failing message should be delivered 3 times ; found {}", failures.load());
  anch::ut::assertThat(invalids == 1, "Invalid message should be delivered once ; found {}", invalids.load());
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH messaging unit tests")
    .description("Test AnCH messaging API with the memory provider")
    .add("msg-message-codec", testMessageCodec)
    .add("msg-queue", testQueue)
    .add("msg-queue-competing", testQueueCompeting)
    .add("msg-receive-timeout", testReceiveTimeout)
    .add("msg-topic-temporary", testTopicTemporary)
    .add("msg-topic-durable", testTopicDurable)
    .add("msg-topic-shared", testTopicShared)
    .add("msg-client-acknowledge", testClientAcknowledge)
    .add("msg-reject", testReject)
    .add("msg-priority", testPriority)
    .add("msg-expiration-delay", testExpirationAndDelay)
    .add("msg-capabilities", testCapabilities)
    .add("msg-listener", testListener)
    .add("msg-listener-retry", testListenerRetry)
    .add("msg-listener-dead-letter", testListenerDeadLetter)
    ;
}

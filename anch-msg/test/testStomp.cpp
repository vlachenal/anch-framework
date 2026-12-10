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
#include <map>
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

// Integration tests of the STOMP driver with a running broker: ANCH_TEST_STOMP_BROKER (rabbitmq, activemq or artemis)
// and ANCH_TEST_STOMP_URL (stomp://guest:guest@localhost:61613/ by default). Each test process uses its own queues
// and topics (random prefix) ; tests of capabilities the broker does not have only check that they are refused.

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

  /*! Tested broker */
  const std::string BROKER = env("ANCH_TEST_STOMP_BROKER", "rabbitmq");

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
   * Dead letter queue of the tests (ActiveMQ: fixed by the broker)
   *
   * \return the queue name
   */
  std::string
  deadLetterQueue() {
    return BROKER == "activemq" ? std::string("ActiveMQ.DLQ") : name("dead-letter");
  }

  /*!
   * Connection configuration
   *
   * \param url the broker URL (environment or default when empty)
   *
   * \return the configuration
   */
  ConnectionConfiguration
  configuration(std::string url = std::string()) {
    ConnectionConfiguration config{"stomp", "STOMP", {
	{"url", url.empty() ? env("ANCH_TEST_STOMP_URL", "stomp://guest:guest@localhost:61613/") : url},
	{"broker", BROKER},
	{"client-id", PREFIX + "client"}
      }};
    if(BROKER != "activemq") {
      config.parameters.emplace("dead-letter-queue", deadLetterQueue());
    }
    if(BROKER == "rabbitmq") {
      config.parameters.emplace("queue-expires", "60000");
    }
    return config;
  }

  /*!
   * Connect to the broker with the driver library (dlopen)
   *
   * \return the connection
   */
  std::shared_ptr<Connection>
  connect() {
    return ConnectionFactory::connect(configuration());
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
   * Receive a message from a receiver which has to have one
   *
   * \param receiver the receiver
   *
   * \return the delivery
   */
  Delivery
  expect(Receiver& receiver) {
    std::optional<Delivery> delivery = receiver.receive(5s);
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
    std::optional<Delivery> delivery = receiver.receive(300ms);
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
   * Check if a message of the dead letter queue can belong to a running test. The dead letter queue of ActiveMQ is
   * shared by every test process and is kept by the broker between runs: messages expired by
   * \c testPriorityExpiration (no test reads them) and messages of previous runs are never consumed by their tests.
   * They have to be removed: the receiver does not get more unacknowledged messages than its prefetch count, and the
   * searched message would not be delivered.
   *
   * \param message the dead letter message
   *
   * \return \c false when the message can be removed
   */
  bool
  awaited(const Message& message) {
    using std::chrono::system_clock;
    // Test processes of one run last a few seconds
    const system_clock::time_point stale = system_clock::now() - 1min;
    return message.getBody() != "expired" && static_cast<system_clock::time_point>(message.getTimestamp()) >= stale;
  }

  /*!
   * Find a message in the dead letter queue and acknowledge it. The dead letter queue of ActiveMQ is shared by the
   * tests run in parallel: messages of other running tests are not acknowledged (given back when the receiver is
   * closed), messages which can not be awaited by a running test are removed (see \ref awaited).
   *
   * \param connection the connection
   * \param body the message body
   *
   * \return \c true when found
   */
  bool
  deadLetter(Connection& connection, std::string_view body) {
    std::unique_ptr<Session> session = connection.session(Acknowledge::CLIENT);
    std::unique_ptr<Receiver> receiver = session->receiver(Queue{deadLetterQueue()});
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while(std::chrono::steady_clock::now() < deadline) {
      std::optional<Delivery> delivery = receiver->receive(200ms);
      if(!delivery) {
	continue;
      }
      if(delivery->message().getBody() == body) {
	delivery->acknowledge();
	receiver->close();
	return true;
      }
      if(!awaited(delivery->message())) {
	delivery->acknowledge();
      }
    }
    receiver->close();
    return false;
  }

}

void
testConnect() {
  std::shared_ptr<Connection> connection = connect();
  anch::ut::assertThat(connection->valid(), "Connection should be valid");
  anch::ut::assertThat(connection->capabilities().has(Capability::TRANSACTIONS), "STOMP has transactions");
  anch::ut::assertThat(!connection->capabilities().has(Capability::DELAY), "STOMP driver has no delay");
  expectError([]() { ConnectionFactory::connect(configuration("stomp://guest:guest@localhost:1/")); },
	      "Connection to a closed port");
  expectError([]() {
    ConnectionConfiguration config = configuration();
    config.parameters.insert_or_assign("broker", "unknown");
    ConnectionFactory::connect(config);
  }, "Unknown broker");
  std::unique_ptr<Session> session = connection->session();
  expectError([&session]() {
    Message message = Message::of<Text>(std::string("x"));
    message.setProperty("destination", "/queue/other");
    session->send(Queue{name("reserved")}, message);
  }, "Reserved property name");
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
  session->send<Text>(queue, std::string("second"));

  std::unique_ptr<Receiver> receiver = session->receiver(queue);
  Delivery first = expect(*receiver);
  const Message& received = first.message();
  anch::ut::assertThat(text(received) == "first", "Unexpected body {}", received.getBody());
  anch::ut::assertThat(received.getId() == message.getId(), "Identifier should be kept");
  anch::ut::assertThat(received.getTimestamp() == message.getTimestamp(), "Timestamp should be kept");
  anch::ut::assertThat(received.getContentType() == message.getContentType(), "Content type should be kept: {}",
		       received.getContentType().toString());
  anch::ut::assertThat(received.getProperty("type-name") == "greeting", "Property should be kept");
  anch::ut::assertThat(received.getProperty("multi:line") == "a\nb", "Escaped property should be kept");
  anch::ut::assertThat(received.getCorrelationId() == "request-1", "Correlation identifier should be kept");
  anch::ut::assertThat(received.getReplyTo() == std::optional<anch::msg::Destination>(Topic{name("replies")}),
		       "Reply destination should be kept");
  anch::ut::assertThat(received.getGroupKey() == "customer-1", "Group key should be kept");
  std::string properties;
  for(const auto& [key, value] : received.getProperties()) {
    properties += key + ' ';
  }
  anch::ut::assertThat(received.getProperties().size() == 2, "Unexpected properties: {}", properties);
  anch::ut::assertThat(first.deliveryCount() == 1, "Unexpected delivery count {}", first.deliveryCount());
  anch::ut::assertThat(text(expect(*receiver).message()) == "second", "Messages should be received in order");
  expectNone(*receiver);
}

void
testCompeting() {
  std::shared_ptr<Connection> connection = connect();
  std::unique_ptr<Session> first = connection->session();
  std::unique_ptr<Session> second = connection->session();
  const Queue queue{name("jobs")};
  std::unique_ptr<Receiver> firstReceiver = first->receiver(queue);
  std::unique_ptr<Receiver> secondReceiver = second->receiver(queue);
  for(int i = 0 ; i < 4 ; ++i) {
    first->send<Text>(queue, std::to_string(i));
  }
  std::set<std::string> received;
  for(Receiver* receiver : {firstReceiver.get(), secondReceiver.get(), firstReceiver.get(), secondReceiver.get()}) {
    while(std::optional<Delivery> delivery = receiver->receive(300ms)) {
      received.insert(text(delivery->message()));
    }
  }
  anch::ut::assertThat(received.size() == 4, "Each message should be received once ; found {} messages",
		       received.size());
}

void
testTopic() {
  std::shared_ptr<Connection> connection = connect();
  std::unique_ptr<Session> session = connection->session();
  const Topic topic{name("events")};
  const Subscription audit{topic, "audit"};
  std::unique_ptr<Receiver> first = session->receiver(Subscription{topic});
  std::unique_ptr<Receiver> second = session->receiver(Subscription{topic});
  std::unique_ptr<Receiver> durable = session->receiver(audit);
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
  expectNone(*durable);
  durable->close();
  session->unsubscribe(audit);
}

void
testShared() {
  std::shared_ptr<Connection> connection = connect();
  std::unique_ptr<Session> first = connection->session();
  const Subscription workers{Topic{name("tasks")}, "workers", true};
  if(!connection->capabilities().has(Capability::SHARED_SUBSCRIPTIONS)) {
    expectError([&first, &workers]() { first->receiver(workers); }, "Shared subscription without capability");
    // ActiveMQ: a subscription which is not shared has one receiver (client identifier)
    const Subscription single{Topic{name("tasks")}, "single"};
    std::unique_ptr<Receiver> receiver = first->receiver(single);
    std::unique_ptr<Session> second = connection->session();
    expectError([&second, &single]() { second->receiver(single); }, "Second receiver of a subscription");
    receiver->close();
    first->unsubscribe(single);
    return;
  }
  std::unique_ptr<Session> second = connection->session();
  std::unique_ptr<Receiver> firstReceiver = first->receiver(workers);
  std::unique_ptr<Receiver> secondReceiver = second->receiver(workers);
  for(int i = 0 ; i < 4 ; ++i) {
    first->send<Text>(Topic{name("tasks")}, std::to_string(i));
  }
  std::set<std::string> received;
  int firstCount = 0;
  while(std::optional<Delivery> delivery = firstReceiver->receive(500ms)) {
    received.insert(text(delivery->message()));
    ++firstCount;
  }
  while(std::optional<Delivery> delivery = secondReceiver->receive(500ms)) {
    received.insert(text(delivery->message()));
  }
  anch::ut::assertThat(received.size() == 4, "Each message should be received once ; found {}", received.size());
  anch::ut::assertThat(firstCount > 0 && firstCount < 4, "Messages should be shared ; first receiver got {}",
		       firstCount);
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

  // Not acknowledged: delivered again by the broker when receiver is closed
  receiver->close();
  receiver = session->receiver(queue);
  delivery = expect(*receiver);
  // Artemis does not count a delivery given back by a closed receiver
  const uint32_t closed = (BROKER == "artemis") ? 1 : 2;
  anch::ut::assertThat(delivery.deliveryCount() == closed, "Unexpected delivery count {}", delivery.deliveryCount());

  // Rejected with new delivery: delivered again by the receiver with its delivery count
  delivery.reject(true);
  delivery = expect(*receiver);
  anch::ut::assertThat(delivery.deliveryCount() == closed + 1, "Unexpected delivery count {}",
		       delivery.deliveryCount());
  anch::ut::assertThat(text(delivery.message()) == "message", "Unexpected message {}", text(delivery.message()));

  // Rejected without new delivery: dead letter queue
  const std::string body = "dead " + name("acknowledged");
  session->send<Text>(queue, body);
  delivery.acknowledge();
  delivery = expect(*receiver);
  delivery.reject(false);
  expectNone(*receiver);
  receiver->close();
  anch::ut::assertThat(deadLetter(*connection, body), "Rejected message should be in the dead letter queue");
}

void
testPriorityExpiration() {
  std::shared_ptr<Connection> connection = connect();
  std::unique_ptr<Session> session = connection->session();
  const Queue queue{name("priorities")};
  const bool priorities = connection->capabilities().has(Capability::PRIORITY);
  if(priorities) {
    session->send<Text>(queue, std::string("low"), SendOptions{.priority = 1});
  } else {
    expectError([&session, &queue]() { session->send<Text>(queue, std::string("low"), SendOptions{.priority = 1}); },
		"Priority without capability");
  }
  session->send<Text>(queue, std::string("expired"), SendOptions{.timeToLive = 1ms});
  session->send<Text>(queue, std::string("normal"));
  if(priorities) {
    session->send<Text>(queue, std::string("high"), SendOptions{.priority = 9});
  }
  std::this_thread::sleep_for(100ms);
  std::unique_ptr<Receiver> receiver = session->receiver(queue);
  std::vector<std::string> expected = priorities ? std::vector<std::string>{"high", "normal", "low"}
                                                 : std::vector<std::string>{"normal"};
  for(const std::string& body : expected) {
    const std::string found = text(expect(*receiver).message());
    anch::ut::assertThat(found == body, "Expected {} ; found {}", body, found);
  }
  expectNone(*receiver);
}

void
testTransaction() {
  std::shared_ptr<Connection> connection = connect();
  std::unique_ptr<Session> session = connection->transactedSession();
  const Queue queue{name("transacted")};
  std::unique_ptr<Session> receiving = connection->session();
  std::unique_ptr<Receiver> receiver = receiving->receiver(queue);
  session->send<Text>(queue, std::string("rolled back"));
  session->rollback();
  session->send<Text>(queue, std::string("committed"));
  expectNone(*receiver);
  session->commit();
  anch::ut::assertThat(text(expect(*receiver).message()) == "committed", "Committed message expected");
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
  const auto deadline = std::chrono::steady_clock::now() + 10s;
  while(!processed && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(10ms);
  }
  retried.stop();
  failing.stop();
  anch::ut::assertThat(processed, "Message should be processed at third delivery ; {} calls", calls.load());
  anch::ut::assertThat(calls == 3, "Unexpected handler calls {}", calls.load());
  anch::ut::assertThat(dead, "Failing message should be in the dead letter queue");
  anch::ut::assertThat(failures == 3, "Failing message should be delivered 3 times ; found {}", failures.load());
}

// TLS (RabbitMQ TLS listener of the STOMP plugin, port 61614) +
namespace {

  /*!
   * TLS test file (created by .github/scripts/rabbitmq-tls.sh)
   *
   * \param file the file name
   *
   * \return the file path
   */
  std::string
  tlsFile(std::string_view file) {
    return env("ANCH_TEST_RABBITMQ_TLS_DIR", "/etc/rabbitmq/tls") + '/' + std::string(file);
  }

  /*!
   * stomp+ssl connection configuration
   *
   * \param parameters the TLS parameters
   * \param url the URL (environment or default when empty)
   *
   * \return the configuration
   */
  ConnectionConfiguration
  tlsConfiguration(std::map<std::string, std::string, std::less<>> parameters, std::string url = std::string()) {
    ConnectionConfiguration config = configuration(url.empty()
						   ? env("ANCH_TEST_STOMP_TLS_URL", "stomp+ssl://guest:guest@localhost:61614/")
						   : url);
    config.parameters.merge(parameters);
    return config;
  }

  /*!
   * Send and receive a message through a connection
   *
   * \param connection the connection
   * \param queue the queue name
   */
  void
  roundTrip(const std::shared_ptr<Connection>& connection, std::string_view queue) {
    std::unique_ptr<Session> session = connection->session();
    session->send<Text>(Queue{name(queue)}, std::string("secret"));
    std::unique_ptr<Receiver> receiver = session->receiver(Queue{name(queue)});
    const std::string body = text(expect(*receiver).message());
    anch::ut::assertThat(body == "secret", "Unexpected message {}", body);
  }

}

void
testTlsAuthority() {
  roundTrip(ConnectionFactory::connect(tlsConfiguration({{"tls-ca", tlsFile("ca.pem")}})), "tls");
  expectError([]() { ConnectionFactory::connect(tlsConfiguration({})); },
	      "Broker certificate signed by an authority which is not in the system store");
  roundTrip(ConnectionFactory::connect(tlsConfiguration({{"tls-verify", "false"}})), "tls-unverified");
}

void
testTlsHostname() {
  std::string url = env("ANCH_TEST_STOMP_TLS_URL", "stomp+ssl://guest:guest@localhost:61614/");
  const std::size_t host = url.find("@localhost:");
  anch::ut::assertThat(host != std::string::npos, "TLS test URL host has to be localhost: {}", url);
  url.replace(host + 1, 9, "127.0.0.1");
  expectError([&url]() { ConnectionFactory::connect(tlsConfiguration({{"tls-ca", tlsFile("ca.pem")}}, url)); },
	      "Address which is not in the broker certificate");
}

void
testTlsClientCertificate() {
  roundTrip(ConnectionFactory::connect(tlsConfiguration({
	  {"tls-ca", tlsFile("ca.pem")},
	  {"tls-cert", tlsFile("client.pem")},
	  {"tls-key", tlsFile("client.key")}
	})), "tls-client");
  roundTrip(ConnectionFactory::connect(tlsConfiguration({
	  {"tls-ca", tlsFile("ca.pem")},
	  {"tls-cert", tlsFile("client.pem")},
	  {"tls-key", tlsFile("client-protected.key")},
	  {"tls-key-password", "anch"}
	})), "tls-client");
  expectError([]() {
    ConnectionFactory::connect(tlsConfiguration({
	  {"tls-ca", tlsFile("ca.pem")},
	  {"tls-cert", tlsFile("client.pem")},
	  {"tls-key", tlsFile("client-protected.key")},
	  {"tls-key-password", "wrong"}
	}));
  }, "Wrong key password");
}

void
testTlsConfiguration() {
  expectError([]() { ConnectionFactory::connect(tlsConfiguration({{"tls-ca", tlsFile("missing.pem")}})); },
	      "Missing authority file");
  expectError([]() {
    ConnectionConfiguration config = configuration();
    config.parameters.emplace("tls-ca", tlsFile("ca.pem"));
    ConnectionFactory::connect(config);
  }, "TLS parameter with a stomp URL");
  expectError([]() { ConnectionFactory::connect(tlsConfiguration({{"tls-cert", tlsFile("client.pem")}})); },
	      "Certificate without key");
  expectError([]() { ConnectionFactory::connect(tlsConfiguration({{"tls-key-password", "anch"}})); },
	      "Key password without key");
  expectError([]() { ConnectionFactory::connect(tlsConfiguration({{"tls-verify", "maybe"}})); },
	      "Invalid tls-verify");
}
// TLS -

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH messaging STOMP tests")
    .description("Test AnCH messaging STOMP driver with a running broker")
    .add("msg-stomp-connect", testConnect)
    .add("msg-stomp-queue", testQueue)
    .add("msg-stomp-competing", testCompeting)
    .add("msg-stomp-topic", testTopic)
    .add("msg-stomp-shared", testShared)
    .add("msg-stomp-acknowledge", testAcknowledge)
    .add("msg-stomp-priority-expiration", testPriorityExpiration)
    .add("msg-stomp-transaction", testTransaction)
    .add("msg-stomp-listener", testListener)
    .add("msg-stomp-tls-authority", testTlsAuthority)
    .add("msg-stomp-tls-hostname", testTlsHostname)
    .add("msg-stomp-tls-client-certificate", testTlsClientCertificate)
    .add("msg-stomp-tls-configuration", testTlsConfiguration)
    ;
}

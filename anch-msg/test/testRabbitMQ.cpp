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

// Integration tests with a RabbitMQ broker: URL from ANCH_TEST_RABBITMQ_URL (amqp://guest:guest@localhost:5672/ by
// default) ; TLS tests: URL from ANCH_TEST_RABBITMQ_TLS_URL (amqps://guest:guest@localhost:5671/ by default),
// certificates created by .github/scripts/rabbitmq-tls.sh in ANCH_TEST_RABBITMQ_TLS_DIR (/etc/rabbitmq/tls by default). Each test process uses its own queues and dead letter queue (random prefix), deleted by the broker one
// minute after their last use.

namespace {

  /*! Names prefix of this process */
  const std::string PREFIX = "anch-test-" + std::string(anch::UUID::random()).substr(0, 8) + '.';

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
   * \param url the broker URL (environment or default)
   *
   * \return the configuration
   */
  ConnectionConfiguration
  configuration(std::optional<std::string> url = std::nullopt) {
    if(!url) {
      const char* env = std::getenv("ANCH_TEST_RABBITMQ_URL");
      url = (env == NULL) ? "amqp://guest:guest@localhost:5672/" : env;
    }
    return ConnectionConfiguration{"rabbitmq", "RabbitMQ", {
	{"url", *url},
	{"dead-letter-queue", name("dead-letter")},
	{"queue-expires", "60000"}
      }};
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
    std::optional<Delivery> delivery = receiver.receive(200ms);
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
   * Wait for a condition
   *
   * \param predicate the condition
   *
   * \return \c true when the condition is true before 10 seconds
   */
  template<typename P>
  bool
  waitFor(P predicate) {
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while(!predicate()) {
      if(std::chrono::steady_clock::now() > deadline) {
	return false;
      }
      std::this_thread::sleep_for(10ms);
    }
    return true;
  }

}

void
testConnect() {
  std::shared_ptr<Connection> connection = connect();
  anch::ut::assertThat(connection->valid(), "Connection should be valid");
  anch::ut::assertThat(connection->capabilities().has(Capability::TRANSACTIONS), "RabbitMQ has transactions");
  anch::ut::assertThat(!connection->capabilities().has(Capability::DELAY), "RabbitMQ has no delay");
  expectError([]() { ConnectionFactory::connect(configuration("amqp://guest:guest@localhost:1/")); },
	      "Connection to a closed port");
  expectError([]() { ConnectionFactory::connect(configuration("amqp://unknown:unknown@localhost:5672/")); },
	      "Invalid credentials");
  std::unique_ptr<Session> session = connection->session();
  expectError([&session]() {
    session->send<Text>(Queue{name("delayed")}, std::string("x"), SendOptions{.delay = 10ms});
  }, "Delayed message");
}

void
testQueue() {
  std::shared_ptr<Connection> connection = connect();
  std::unique_ptr<Session> session = connection->session();
  const Queue queue{name("queue")};
  Message message = Message::of<Text>(std::string("first"));
  message.setProperty("type", "greeting");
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
  anch::ut::assertThat(received.getProperty("type") == "greeting", "Property should be kept");
  anch::ut::assertThat(received.getCorrelationId() == "request-1", "Correlation identifier should be kept");
  anch::ut::assertThat(received.getReplyTo() == std::optional<anch::msg::Destination>(Topic{name("replies")}),
		       "Reply destination should be kept");
  anch::ut::assertThat(received.getGroupKey() == "customer-1", "Group key should be kept");
  anch::ut::assertThat(received.getProperties().size() == 1, "Unexpected properties count {}",
		       received.getProperties().size());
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
  for(int i = 0 ; i < 4 ; ++i) {
    std::optional<Delivery> delivery = firstReceiver->receive(100ms);
    if(!delivery) {
      delivery = secondReceiver->receive(100ms);
    }
    if(delivery) {
      received.insert(text(delivery->message()));
    }
  }
  while(std::optional<Delivery> delivery = secondReceiver->receive(200ms)) {
    received.insert(text(delivery->message()));
  }
  anch::ut::assertThat(received.size() == 4, "Each message should be received once ; found {} messages",
		       received.size());
  expectNone(*firstReceiver);
  expectNone(*secondReceiver);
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

  // Durable subscription keeps messages while it has no receiver
  durable->close();
  session->send<Text>(topic, std::string("kept"));
  durable = session->receiver(audit);
  anch::ut::assertThat(text(expect(*durable).message()) == "kept", "Durable subscription should keep message");
  durable->close();
  session->unsubscribe(audit);
  session->send<Text>(topic, std::string("dropped"));
  durable = session->receiver(audit);
  expectNone(*durable);
  durable->close();
  session->unsubscribe(audit);

  // A subscription which is not shared has one receiver
  std::unique_ptr<Session> other = connection->session();
  std::unique_ptr<Receiver> exclusive = session->receiver(audit);
  expectError([&other, &audit]() { other->receiver(audit); }, "Second receiver of a subscription which is not shared");
  exclusive->close();
  session->unsubscribe(audit);
}

void
testShared() {
  std::shared_ptr<Connection> connection = connect();
  std::unique_ptr<Session> first = connection->session();
  std::unique_ptr<Session> second = connection->session();
  const Subscription workers{Topic{name("tasks")}, "workers", true};
  std::unique_ptr<Receiver> firstReceiver = first->receiver(workers);
  std::unique_ptr<Receiver> secondReceiver = second->receiver(workers);
  for(int i = 0 ; i < 4 ; ++i) {
    first->send<Text>(Topic{name("tasks")}, std::to_string(i));
  }
  std::set<std::string> received;
  int firstCount = 0;
  while(std::optional<Delivery> delivery = firstReceiver->receive(300ms)) {
    received.insert(text(delivery->message()));
    ++firstCount;
  }
  while(std::optional<Delivery> delivery = secondReceiver->receive(300ms)) {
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

  // Not acknowledged: delivered again when receiver is closed
  receiver->close();
  receiver = session->receiver(queue);
  delivery = expect(*receiver);
  anch::ut::assertThat(delivery.deliveryCount() == 2, "Unexpected delivery count {}", delivery.deliveryCount());

  // Rejected with new delivery: published again with its delivery count
  delivery.reject(true);
  delivery = expect(*receiver);
  anch::ut::assertThat(delivery.deliveryCount() == 3, "Unexpected delivery count {}", delivery.deliveryCount());
  anch::ut::assertThat(text(delivery.message()) == "message", "Unexpected message {}", text(delivery.message()));

  // Rejected without new delivery: dead letter queue
  delivery.reject(false);
  expectNone(*receiver);
  std::unique_ptr<Receiver> deadLetters = session->receiver(Queue{name("dead-letter")});
  Delivery dead = expect(*deadLetters);
  anch::ut::assertThat(text(dead.message()) == "message", "Unexpected dead letter {}", text(dead.message()));
  dead.acknowledge();
  expectNone(*deadLetters);
}

void
testPriorityExpiration() {
  std::shared_ptr<Connection> connection = connect();
  std::unique_ptr<Session> session = connection->session();
  const Queue queue{name("priorities")};
  session->send<Text>(queue, std::string("low"), SendOptions{.priority = 1});
  session->send<Text>(queue, std::string("expired"), SendOptions{.timeToLive = 1ms});
  session->send<Text>(queue, std::string("normal"));
  session->send<Text>(queue, std::string("high"), SendOptions{.priority = 9});
  std::this_thread::sleep_for(50ms);
  std::unique_ptr<Receiver> receiver = session->receiver(queue);
  for(std::string expected : {"high", "normal", "low"}) {
    const std::string found = text(expect(*receiver).message());
    anch::ut::assertThat(found == expected, "Expected {} ; found {}", expected, found);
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
  Listener failing(connection, Queue{name("failing")}, [&failures](const Message&) {
    ++failures;
    throw std::runtime_error("permanent failure");
  }, ListenerOptions{.maxDeliveries = 3, .pollTimeout = 100ms});
  retried.start();
  failing.start();
  std::unique_ptr<Session> session = connection->session();
  session->send<Text>(Queue{name("retried")}, std::string("retry"));
  session->send<Text>(Queue{name("failing")}, std::string("failing"));
  std::unique_ptr<Receiver> deadLetters = session->receiver(Queue{name("dead-letter")});
  const bool dead = deadLetters->receive(10s).has_value();
  const bool done = waitFor([&processed]() { return processed.load(); });
  retried.stop();
  failing.stop();
  anch::ut::assertThat(done, "Message should be processed at third delivery ; {} calls", calls.load());
  anch::ut::assertThat(calls == 3, "Unexpected handler calls {}", calls.load());
  anch::ut::assertThat(dead, "Failing message should be in the dead letter queue");
  anch::ut::assertThat(failures == 3, "Failing message should be delivered 3 times ; found {}", failures.load());
}

// TLS +
namespace {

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
   * amqps connection configuration
   *
   * \param parameters the TLS parameters
   * \param url the URL (environment or default when empty)
   *
   * \return the configuration
   */
  ConnectionConfiguration
  tlsConfiguration(std::map<std::string, std::string, std::less<>> parameters, std::string url = std::string()) {
    ConnectionConfiguration config = configuration(url.empty()
						   ? env("ANCH_TEST_RABBITMQ_TLS_URL", "amqps://guest:guest@localhost:5671/")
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
}

void
testTlsHostname() {
  std::string url = env("ANCH_TEST_RABBITMQ_TLS_URL", "amqps://guest:guest@localhost:5671/");
  const std::size_t host = url.find("@localhost");
  anch::ut::assertThat(host != std::string::npos, "TLS test URL host has to be localhost: {}", url);
  url.replace(host + 1, 9, "127.0.0.1");
  expectError([&url]() { ConnectionFactory::connect(tlsConfiguration({{"tls-ca", tlsFile("ca.pem")}}, url)); },
	      "Host name which is not in the broker certificate");
  roundTrip(ConnectionFactory::connect(tlsConfiguration({{"tls-verify", "false"}}, url)), "tls-unverified");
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
  expectError([]() {
    ConnectionFactory::connect(tlsConfiguration({{"tls-ca", tlsFile("missing.pem")}}));
  }, "Missing authorities file");
}

void
testTlsConfiguration() {
  expectError([]() {
    ConnectionConfiguration config = configuration();
    config.parameters.emplace("tls-ca", tlsFile("ca.pem"));
    ConnectionFactory::connect(config);
  }, "TLS parameter with an amqp URL");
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
    .name("AnCH messaging RabbitMQ tests")
    .description("Test AnCH messaging RabbitMQ driver with a running broker")
    .add("msg-rabbitmq-connect", testConnect)
    .add("msg-rabbitmq-queue", testQueue)
    .add("msg-rabbitmq-competing", testCompeting)
    .add("msg-rabbitmq-topic", testTopic)
    .add("msg-rabbitmq-shared", testShared)
    .add("msg-rabbitmq-acknowledge", testAcknowledge)
    .add("msg-rabbitmq-priority-expiration", testPriorityExpiration)
    .add("msg-rabbitmq-transaction", testTransaction)
    .add("msg-rabbitmq-listener", testListener)
    .add("msg-rabbitmq-tls-authority", testTlsAuthority)
    .add("msg-rabbitmq-tls-hostname", testTlsHostname)
    .add("msg-rabbitmq-tls-client-certificate", testTlsClientCertificate)
    .add("msg-rabbitmq-tls-configuration", testTlsConfiguration)
    ;
}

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

// Integration tests of the Redis streams driver with a running server: ANCH_TEST_REDIS_URL (redis://localhost:6379
// by default ; rediss:// for TLS, with the certificates of cmake/tls-certificates.sh in ANCH_TEST_REDIS_TLS_DIR,
// /etc/valkey/tls by default), ANCH_TEST_REDIS_COMMANDS (auto or compatible) and ANCH_TEST_REDIS_NACK (1 when the
// server has XNACK and commands are detected). Each test process uses its own streams (random key prefix).

namespace {

  /*! Keys prefix of this process */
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

  /*! Commands of the server */
  const std::string COMMANDS = env("ANCH_TEST_REDIS_COMMANDS", "auto");

  /*! \c true when XNACK is used */
  const bool NACK = (env("ANCH_TEST_REDIS_NACK", "0") == "1");

  /*! Dead letter stream of the tests (prefixed) */
  const std::string DEAD_LETTER = "dead-letter";

  /*!
   * TLS test file (created by cmake/tls-certificates.sh)
   *
   * \param file the file name
   *
   * \return the file path
   */
  std::string
  tlsFile(std::string_view file) {
    return env("ANCH_TEST_REDIS_TLS_DIR", "/etc/valkey/tls") + '/' + std::string(file);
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
    ConnectionConfiguration config{"redis", "redis", {
	{"url", env("ANCH_TEST_REDIS_URL", "redis://localhost:6379")},
	{"commands", COMMANDS},
	{"key-prefix", PREFIX},
	{"dead-letter-stream", DEAD_LETTER},
	{"claim-idle", "500"}
      }};
    if(config.parameters.at("url").starts_with("rediss://")) {
      config.parameters.emplace("tls-ca", tlsFile("ca.pem"));
    }
    for(const auto& [key, value] : parameters) {
      config.parameters.insert_or_assign(key, value);
    }
    return config;
  }

  /*!
   * Connect to the server with the driver library (dlopen)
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
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while(received < count && std::chrono::steady_clock::now() < deadline) {
      for(std::size_t i = 0 ; i < receivers.size() ; ++i) {
	if(std::optional<Delivery> delivery = receivers[i]->receive(100ms)) {
	  res[i].push_back(text(delivery->message()));
	  ++received;
	}
      }
    }
    return res;
  }

  /*!
   * Find a message in the dead letter stream
   *
   * \param connection the connection
   * \param body the message body
   *
   * \return \c true when found
   */
  bool
  deadLetter(Connection& connection, std::string_view body) {
    std::unique_ptr<Session> session = connection.session();
    std::unique_ptr<Receiver> receiver = session->receiver(Queue{DEAD_LETTER});
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while(std::chrono::steady_clock::now() < deadline) {
      std::optional<Delivery> delivery = receiver->receive(200ms);
      if(delivery && delivery->message().getBody() == body) {
	anch::ut::assertThat(delivery->message().getProperties().empty(), "Dead letter fields are not properties");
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
  anch::ut::assertThat(caps.has(Capability::TRANSACTIONS) && caps.has(Capability::DELIVERY_COUNT)
		       && caps.has(Capability::EXPIRATION) && caps.has(Capability::DEAD_LETTER),
		       "Redis driver has transactions, delivery count, expiration and dead letter");
  anch::ut::assertThat(!caps.has(Capability::PRIORITY) && !caps.has(Capability::DELAY),
		       "Redis driver has neither priority nor delay");
  expectError([]() { connect({{"url", "redis://localhost:1"}}); }, "Connection to a closed port");
  expectError([]() { connect({{"url", "redis://localhost:6379"}, {"tls-verify", "false"}}); },
	      "TLS parameter with a redis URL");
  expectError([]() { connect({{"url", "redis://localhost:6379/x"}}); }, "Invalid database");
  expectError([]() { connect({{"commands", "unknown"}}); }, "Unknown commands mode");
  expectError([]() { connect({{"url", "redis://unknown:wrong@localhost:6379"}}); }, "Wrong credentials");

  std::unique_ptr<Session> session = connection->session();
  expectError([&session]() {
    session->send<Text>(Queue{"refused"}, std::string("x"), SendOptions{.priority = 1});
  }, "Priority");
  expectError([&session]() {
    Message message = Message::of<Text>(std::string("x"));
    message.setProperty("body", "other");
    session->send(Queue{"reserved"}, message);
  }, "Reserved property name");
  expectError([&session]() { session->receiver(Subscription{Topic{"single"}, "single"}); },
	      "Durable subscription which is not shared");
}

void
testQueue() {
  std::shared_ptr<Connection> connection = connect();
  std::unique_ptr<Session> session = connection->session();
  const Queue queue{"queue"};
  Message message = Message::of<Text>(std::string("first"));
  message.setProperty("type-name", "greeting");
  message.setProperty("multi:line", "a\nb");
  message.setCorrelationId("request-1");
  message.setReplyTo(Topic{"replies"});
  message.setGroupKey("customer-1");
  session->send(queue, message);
  session->send<Text>(queue, std::string("second"));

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
  anch::ut::assertThat(received.getReplyTo() == std::optional<anch::msg::Destination>(Topic{"replies"}),
		       "Reply destination should be kept");
  anch::ut::assertThat(received.getGroupKey() == "customer-1", "Group key should be kept");
  anch::ut::assertThat(received.getProperties().size() == 2, "Unexpected properties count {}",
		       received.getProperties().size());
  anch::ut::assertThat(first.deliveryCount() == 1, "Unexpected delivery count {}", first.deliveryCount());
  anch::ut::assertThat(text(expect(*receiver).message()) == "second", "Messages should be received in order");
  expectNone(*receiver);
}

void
testCompeting() {
  std::shared_ptr<Connection> connection = connect({{"prefetch", "1"}});
  std::unique_ptr<Session> first = connection->session();
  std::unique_ptr<Session> second = connection->session();
  const Queue queue{"jobs"};
  std::unique_ptr<Receiver> firstReceiver = first->receiver(queue);
  std::unique_ptr<Receiver> secondReceiver = second->receiver(queue);
  for(int i = 0 ; i < 8 ; ++i) {
    first->send<Text>(queue, std::to_string(i));
  }
  std::vector<std::vector<std::string>> received = collect({firstReceiver.get(), secondReceiver.get()}, 8);
  std::set<std::string> all(received[0].begin(), received[0].end());
  all.insert(received[1].begin(), received[1].end());
  anch::ut::assertThat(all.size() == 8 && received[0].size() + received[1].size() == 8,
		       "Each message should be received once ; found {} + {} messages", received[0].size(),
		       received[1].size());
  anch::ut::assertThat(!received[0].empty() && !received[1].empty(), "Messages should be shared: {} + {}",
		       received[0].size(), received[1].size());
  expectNone(*firstReceiver);
  expectNone(*secondReceiver);
}

void
testTopic() {
  std::shared_ptr<Connection> connection = connect();
  std::unique_ptr<Session> session = connection->session();
  const Topic topic{"events"};
  const Subscription audit{topic, "audit", true};
  session->send<Text>(topic, std::string("before"));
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
  session->send<Text>(topic, std::string("new"));
  anch::ut::assertThat(text(expect(*durable).message()) == "new", "New subscription starts at its creation");
  durable->close();
  session->unsubscribe(audit);
}

void
testShared() {
  std::shared_ptr<Connection> connection = connect({{"prefetch", "1"}});
  std::unique_ptr<Session> first = connection->session();
  std::unique_ptr<Session> second = connection->session();
  const Topic topic{"tasks"};
  const Subscription workers{topic, "workers", true};
  std::unique_ptr<Receiver> firstReceiver = first->receiver(workers);
  std::unique_ptr<Receiver> secondReceiver = second->receiver(workers);
  for(int i = 0 ; i < 8 ; ++i) {
    first->send<Text>(topic, std::to_string(i));
  }
  std::vector<std::vector<std::string>> received = collect({firstReceiver.get(), secondReceiver.get()}, 8);
  anch::ut::assertThat(received[0].size() + received[1].size() == 8, "Each message should be received once ; found {}",
		       received[0].size() + received[1].size());
  anch::ut::assertThat(!received[0].empty() && !received[1].empty(), "Messages should be shared: {} + {}",
		       received[0].size(), received[1].size());
  firstReceiver->close();
  secondReceiver->close();
  first->unsubscribe(workers);
}

void
testAcknowledge() {
  std::shared_ptr<Connection> connection = connect();
  std::unique_ptr<Session> session = connection->session(Acknowledge::CLIENT);
  const Queue queue{"acknowledged"};
  session->send<Text>(queue, std::string("message"));
  std::unique_ptr<Receiver> receiver = session->receiver(queue);
  Delivery delivery = expect(*receiver);
  anch::ut::assertThat(!delivery.isSettled(), "CLIENT mode should not acknowledge at reception");

  // Not acknowledged: given back to the group without counting a delivery (XNACK), or claimed by the next receiver
  // after claim-idle
  receiver->close();
  receiver = session->receiver(queue);
  delivery = expect(*receiver);
  const uint32_t closed = NACK ? 1 : 2;
  anch::ut::assertThat(delivery.deliveryCount() == closed, "Unexpected delivery count {}", delivery.deliveryCount());

  // Rejected with new delivery
  delivery.reject(true);
  delivery = expect(*receiver);
  anch::ut::assertThat(delivery.deliveryCount() == closed + 1, "Unexpected delivery count {}",
		       delivery.deliveryCount());
  anch::ut::assertThat(text(delivery.message()) == "message", "Unexpected message {}", text(delivery.message()));

  // Rejected without new delivery: dead letter stream
  delivery.reject(false);
  expectNone(*receiver);
  receiver->close();
  anch::ut::assertThat(deadLetter(*connection, "message"), "Rejected message should be in the dead letter stream");
}

void
testAbandoned() {
  std::shared_ptr<Connection> connection = connect();
  std::unique_ptr<Session> stopped = connection->session(Acknowledge::CLIENT);
  const Queue queue{"abandoned"};
  stopped->send<Text>(queue, std::string("abandoned"));
  // Receiver of a stopped process: neither acknowledged nor closed
  std::unique_ptr<Receiver> receiver = stopped->receiver(queue);
  Delivery delivery = expect(*receiver);
  std::unique_ptr<Session> other = connection->session();
  std::unique_ptr<Receiver> next = other->receiver(queue);
  expectNone(*next);
  std::this_thread::sleep_for(500ms);
  Delivery claimed = expect(*next);
  anch::ut::assertThat(text(claimed.message()) == "abandoned" && claimed.deliveryCount() == 2,
		       "Abandoned message should be delivered again after claim-idle ; found {} ({})",
		       text(claimed.message()), claimed.deliveryCount());
}

void
testTransaction() {
  std::shared_ptr<Connection> connection = connect();
  std::unique_ptr<Session> session = connection->transactedSession();
  const Queue queue{"transacted"};
  std::unique_ptr<Session> receiving = connection->session();
  std::unique_ptr<Receiver> receiver = receiving->receiver(queue);
  session->send<Text>(queue, std::string("rolled back"));
  session->rollback();
  session->send<Text>(queue, std::string("committed"));
  expectNone(*receiver);
  session->commit();
  anch::ut::assertThat(text(expect(*receiver).message()) == "committed", "Committed message expected");
  expectNone(*receiver);

  // Acknowledgements are part of the transaction
  const Queue processed{"processed"};
  receiving->send<Text>(processed, std::string("processed"));
  std::unique_ptr<Receiver> transacted = session->receiver(processed);
  Delivery delivery = expect(*transacted);
  session->send<Text>(queue, std::string("result"));
  session->rollback();
  delivery = expect(*transacted);
  anch::ut::assertThat(text(delivery.message()) == "processed" && delivery.deliveryCount() == 2,
		       "Message acknowledged in a rolled back transaction should be delivered again ; found {} ({})",
		       text(delivery.message()), delivery.deliveryCount());
  session->send<Text>(queue, std::string("result"));
  session->commit();
  anch::ut::assertThat(text(expect(*receiver).message()) == "result", "Committed result expected");
  transacted->close();
  transacted = session->receiver(processed);
  expectNone(*transacted);
}

void
testExpiration() {
  std::shared_ptr<Connection> connection = connect();
  std::unique_ptr<Session> session = connection->session();
  const Queue queue{"expiring"};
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
  Listener retried(connection, Queue{"retried"}, [&calls, &processed](const Message& message) {
    if(++calls < 3) {
      throw std::runtime_error("temporary failure");
    }
    processed = (text(message) == "retry");
  }, ListenerOptions{.threads = 2, .pollTimeout = 100ms});
  const std::string body = "failing " + PREFIX;
  Listener failing(connection, Queue{"failing"}, [&failures](const Message&) {
    ++failures;
    throw std::runtime_error("permanent failure");
  }, ListenerOptions{.maxDeliveries = 3, .pollTimeout = 100ms});
  retried.start();
  failing.start();
  std::unique_ptr<Session> session = connection->session();
  session->send<Text>(Queue{"retried"}, std::string("retry"));
  session->send<Text>(Queue{"failing"}, body);
  const bool dead = deadLetter(*connection, body);
  const auto deadline = std::chrono::steady_clock::now() + 10s;
  while(!processed && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(10ms);
  }
  retried.stop();
  failing.stop();
  anch::ut::assertThat(processed, "Message should be processed at third delivery ; {} calls", calls.load());
  anch::ut::assertThat(calls == 3, "Unexpected handler calls {}", calls.load());
  anch::ut::assertThat(dead, "Failing message should be in the dead letter stream");
  anch::ut::assertThat(failures == 3, "Failing message should be delivered 3 times ; found {}", failures.load());
}

// TLS (server URL in ANCH_TEST_REDIS_URL: rediss://) +
namespace {

  /*!
   * Send and receive a message through a connection
   *
   * \param connection the connection
   * \param queue the queue name
   */
  void
  roundTrip(const std::shared_ptr<Connection>& connection, std::string_view queue) {
    std::unique_ptr<Session> session = connection->session();
    session->send<Text>(Queue{std::string(queue)}, std::string("secret"));
    std::unique_ptr<Receiver> receiver = session->receiver(Queue{std::string(queue)});
    const std::string body = text(expect(*receiver).message());
    anch::ut::assertThat(body == "secret", "Unexpected message {}", body);
  }

}

void
testTlsAuthority() {
  roundTrip(connect(), "tls");
  expectError([]() { connect({{"tls-ca", tlsFile("other-ca.pem")}}); }, "Server certificate of another authority");
  // Without verification: tls-ca removed
  ConnectionConfiguration config = configuration({{"tls-verify", "false"}});
  config.parameters.erase("tls-ca");
  roundTrip(ConnectionFactory::connect(config), "tls-unverified");
}

void
testTlsHostname() {
  std::string url = env("ANCH_TEST_REDIS_URL", "rediss://localhost:6390");
  const std::size_t host = url.find("localhost");
  anch::ut::assertThat(host != std::string::npos, "TLS test URL host has to be localhost: {}", url);
  url.replace(host, 9, "127.0.0.1");
  expectError([&url]() { connect({{"url", url}}); }, "Address which is not in the server certificate");
}

void
testTlsClientCertificate() {
  roundTrip(connect({{"tls-cert", tlsFile("client.pem")}, {"tls-key", tlsFile("client.key")}}), "tls-client");
  roundTrip(connect({
	{"tls-cert", tlsFile("client.pem")},
	{"tls-key", tlsFile("client-protected.key")},
	{"tls-key-password", "anch"}
      }), "tls-client");
  expectError([]() {
    connect({
	{"tls-cert", tlsFile("client.pem")},
	{"tls-key", tlsFile("client-protected.key")},
	{"tls-key-password", "wrong"}
      });
  }, "Wrong key password");
}

void
testTlsConfiguration() {
  expectError([]() { connect({{"tls-ca", tlsFile("missing.pem")}}); }, "Missing authority file");
  expectError([]() { connect({{"tls-cert", tlsFile("client.pem")}}); }, "Certificate without key");
  expectError([]() { connect({{"tls-key-password", "anch"}}); }, "Key password without key");
  expectError([]() { connect({{"tls-verify", "maybe"}}); }, "Invalid tls-verify");
}
// TLS -

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH messaging Redis tests")
    .description("Test AnCH messaging Redis streams driver with a running server")
    .add("msg-redis-connect", testConnect)
    .add("msg-redis-queue", testQueue)
    .add("msg-redis-competing", testCompeting)
    .add("msg-redis-topic", testTopic)
    .add("msg-redis-shared", testShared)
    .add("msg-redis-acknowledge", testAcknowledge)
    .add("msg-redis-abandoned", testAbandoned)
    .add("msg-redis-transaction", testTransaction)
    .add("msg-redis-expiration", testExpiration)
    .add("msg-redis-listener", testListener)
    .add("msg-redis-tls-authority", testTlsAuthority)
    .add("msg-redis-tls-hostname", testTlsHostname)
    .add("msg-redis-tls-client-certificate", testTlsClientCertificate)
    .add("msg-redis-tls-configuration", testTlsConfiguration)
    ;
}

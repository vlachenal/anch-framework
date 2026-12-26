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
#include "msg/memoryBroker.hpp"
#include "msg/msgException.hpp"
#include "codec/text.hpp"
#include "ini/parser.hpp"

#include "ut/assert.hpp"
#include "ut/unit.hpp"

#include <chrono>
#include <functional>
#include <map>

using anch::msg::Connection;
using anch::msg::ConnectionConfiguration;
using anch::msg::ConnectionFactory;
using anch::msg::Delivery;
using anch::msg::MsgException;
using anch::msg::Queue;
using anch::msg::Receiver;
using anch::codec::Text;
using namespace std::chrono_literals;


namespace {

  /*!
   * Factory of the msg.ini configuration
   *
   * \return the factory
   */
  ConnectionFactory
  factory() {
    const anch::ini::Section root = anch::ini::parse(std::string("msg.ini"));
    return ConnectionFactory(root.getSections().at("anch::msg"));
  }

  /*!
   * Check that a message sent with a connection is received with another one
   *
   * \param sender the sending connection
   * \param receiver the receiving connection
   *
   * \return \c true when the message is received
   */
  bool
  shared(Connection& sender, Connection& receiver) {
    std::unique_ptr<anch::msg::Session> receiving = receiver.session();
    std::unique_ptr<Receiver> queue = receiving->receiver(Queue{"factory"});
    sender.session()->send<Text>(Queue{"factory"}, std::string("shared"));
    return queue->receive(100ms).has_value();
  }

  /*!
   * Expect a messaging exception
   *
   * \param function the function which has to raise it
   * \param what what is tested
   * \param message text expected in the exception message
   */
  template<typename F>
  void
  expectError(F function, std::string_view what, std::string_view message) {
    std::string error;
    try {
      function();
    } catch(const MsgException& exc) {
      error = exc.what();
    }
    anch::ut::assertThat(error.find(message) != std::string::npos, "{} should raise an exception with '{}' ; found '{}'",
			 what, message, error);
  }

}

void
testFactoryMemory() {
  ConnectionFactory connections = factory();
  const ConnectionConfiguration& local = connections.configuration("local");
  anch::ut::assertThat(local.driver == "memory", "Unexpected driver {}", local.driver);
  anch::ut::assertThat(local.parameter("broker") == "tests", "Unexpected broker parameter");
  std::shared_ptr<Connection> first = connections.connect("local");
  std::shared_ptr<Connection> second = connections.connect("other");
  std::shared_ptr<Connection> isolated = connections.connect("isolated");
  anch::ut::assertThat(first->capabilities().has(anch::msg::Capability::DELAY), "Memory connection expected");
  anch::ut::assertThat(shared(*first, *second), "Connections with the same broker should share queues");
  anch::ut::assertThat(!shared(*first, *isolated), "Connections with other brokers should not share queues");
  expectError([&connections]() { connections.configuration("ignored"); }, "Configuration without driver",
	      "does not exist");
  expectError([&connections]() { connections.connect("missing"); }, "Missing configuration", "does not exist");
}

void
testFactoryDottedParameters() {
  const ConnectionConfiguration configuration = factory().configuration("dotted");
  anch::ut::assertThat(configuration.driver == "memory", "Unexpected driver {}", configuration.driver);
  const std::map<std::string, std::string, std::less<>> expected = {
    {"kafka.acks", "all"},
    {"kafka.linger.ms", "5"},
    {"kafka.ssl.ca.location", "/etc/ssl/ca.pem"}
  };
  for(const auto& [key, value] : configuration.parameters) {
    anch::ut::assertThat(expected.contains(key), "Unexpected parameter {}={}", key, value);
  }
  for(const auto& [key, value] : expected) {
    anch::ut::assertThat(configuration.parameter(key) == value, "{} should be {} ; found '{}'", key, value,
			 configuration.parameter(key).value_or("<none>"));
  }
}

void
testFactoryRegisteredDriver() {
  anch::msg::MemoryBroker broker;
  std::string url;
  ConnectionFactory::registerDriver("Custom", [&broker, &url](const ConnectionConfiguration& configuration) {
    url = configuration.parameter("url").value_or("");
    return broker.connect();
  });
  std::shared_ptr<Connection> connection = factory().connect("custom");
  anch::ut::assertThat(url == "custom://localhost", "Unexpected url parameter '{}'", url);
  anch::ut::assertThat(shared(*connection, *broker.connect()), "Registered driver connection expected");
  ConnectionFactory::registerDriver("custom", [](const ConnectionConfiguration&) {
    return std::shared_ptr<Connection>();
  });
  expectError([]() { factory().connect("custom"); }, "Driver without connection", "did not create a connection");
}

void
testFactoryLibrary() {
  expectError([]() { factory().connect("unknown"); }, "Unknown driver", "libanch-msg-nothing.so");
  ConnectionFactory connections;
  connections.add(ConnectionConfiguration{"empty", "", {}});
  expectError([&connections]() { connections.connect("empty"); }, "Configuration without driver", "has no driver");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH messaging connections factory unit tests")
    .description("Test AnCH messaging connections factory")
    .add("msg-factory-memory", testFactoryMemory)
    .add("msg-factory-dotted-parameters", testFactoryDottedParameters)
    .add("msg-factory-registered-driver", testFactoryRegisteredDriver)
    .add("msg-factory-library", testFactoryLibrary)
    ;
}

/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2012 Vincent Lachenal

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
#include "log/logstashWriter.hpp"
#include "log/mdc.hpp"

#include "crypto/tls.hpp"
#include "json/value.hpp"
#include "network/tcpServer.hpp"
#include "network/tlsStream.hpp"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "ut/assert.hpp"
#include "ut/threadErrors.hpp"
#include "ut/unit.hpp"

using anch::log::Level;
using anch::log::LogstashWriter;
using anch::log::Record;
using anch::network::TcpServer;
using anch::network::TcpStream;
using anch::network::TlsServer;
using anch::network::TlsStream;

using namespace std::chrono_literals;

namespace {

  /*! Timeout of every blocking reception: a broken test fails instead of hanging */
  constexpr auto TIMEOUT = 30s;

  /*! Options of a writer */
  using Options = std::map<std::string, std::string>;

  /*!
   * Create a writer
   *
   * \param port the port of the server
   * \param options the other options
   *
   * \return the writer
   */
  std::unique_ptr<LogstashWriter>
  create(uint16_t port, const Options& options = {}) {
    anch::conf::Section section;
    section.putValue("host", "localhost");
    section.putValue("port", std::to_string(port));
    section.putValue("retry-delay", "50");
    section.putValue("stop-timeout", "20000"); // loaded CI machines
    for(const auto& [name, value] : options) {
      section.putValue(name, value);
    }
    return std::make_unique<LogstashWriter>(section);
  }

  /*!
   * Write messages which are numbers
   *
   * \param writer the writer
   * \param first the first number
   * \param last the last number (included)
   */
  void
  write(LogstashWriter& writer, int first, int last) {
    for(int i = first ; i <= last ; ++i) {
      const std::string message = std::to_string(i);
      writer.write(Record{"test", Level::INFO, message});
    }
  }

  /*!
   * Read the message of the next line
   *
   * \param stream the connection
   *
   * \return the message, \c std::nullopt at the end of the connection
   */
  std::optional<std::string>
  read(std::istream& stream) {
    std::string line;
    if(!std::getline(stream, line)) {
      return std::nullopt;
    }
    const anch::json::Value object = anch::json::parse(line);
    const anch::json::Value* message = object.find("message");
    anch::ut::assertThat(message != nullptr && message->text() != nullptr, "No message in {}", line);
    return *message->text();
  }

  /*!
   * Read messages which are numbers
   *
   * \param stream the connection
   * \param first the first expected number
   * \param last the last expected number (included)
   */
  void
  expect(std::istream& stream, int first, int last) {
    for(int i = first ; i <= last ; ++i) {
      const std::optional<std::string> message = read(stream);
      anch::ut::assertThat(message.has_value(), "Connection closed before message {}", i);
      anch::ut::assertThat(*message == std::to_string(i), "{} instead of {}", *message, i);
    }
  }

  /*!
   * Accept a connection
   *
   * \param server the server
   *
   * \return the connected socket, with a reception timeout
   */
  anch::network::Socket
  accept(TcpServer& server) {
    server.getSocket().setReceiveTimeout(TIMEOUT);
    anch::network::Socket socket = server.acceptSocket();
    socket.setReceiveTimeout(TIMEOUT);
    return socket;
  }

  /*!
   * Get a port without server
   *
   * \return the port
   */
  uint16_t
  freePort() {
    return TcpServer("localhost", 0).getAddress().getPort();
  }

  /*!
   * Duration of the destruction of a writer
   *
   * \param writer the writer
   *
   * \return the duration
   */
  std::chrono::steady_clock::duration
  destroy(std::unique_ptr<LogstashWriter> writer) {
    const auto start = std::chrono::steady_clock::now();
    writer.reset();
    return std::chrono::steady_clock::now() - start;
  }

  // Connection +
  /*! Lines and their fields */
  void
  testLines() {
    TcpServer server("localhost", 0);
    auto writer = create(server.getAddress().getPort(), {{"low-priority", "false"}}); // ignored
    anch::log::MDC.put("requestId", "42");
    writer->write(Record{"org::myapp::Main", Level::WARN, "two\nlines"});
    anch::log::MDC.remove("requestId");
    TcpStream peer(accept(server));
    std::string line;
    anch::ut::assertTrue(static_cast<bool>(std::getline(peer, line)), "No line");
    const anch::json::Value object = anch::json::parse(line);
    for(const auto& [name, value] : Options{{"logger_name", "org::myapp::Main"}, {"level", "WARN"},
					     {"message", "two\nlines"}, {"requestId", "42"}}) {
      const anch::json::Value* field = object.find(name);
      anch::ut::assertThat(field != nullptr && field->text() != nullptr && *field->text() == value,
			   "{}: {}", name, line);
    }
    write(*writer, 0, 9);
    expect(peer, 0, 9);
  }

  /*! The application starts before Logstash */
  void
  testAbsent() {
    const uint16_t port = freePort();
    auto writer = create(port);
    write(*writer, 0, 99);
    std::this_thread::sleep_for(200ms); // several attempts
    write(*writer, 100, 199);
    TcpServer server("localhost", port);
    TcpStream peer(accept(server));
    expect(peer, 0, 199);
  }

  /*! Logstash restarts */
  void
  testReconnection() {
    TcpServer server("localhost", 0);
    auto writer = create(server.getAddress().getPort());
    for(int i = 0 ; i < 3 ; ++i) {
      write(*writer, 10 * i, 10 * i + 9);
      {
	TcpStream peer(accept(server));
	expect(peer, 10 * i, 10 * i + 9);
      }
      std::this_thread::sleep_for(100ms); // the closure is received before the next message: nothing is lost
    }
  }

  /*! Messages from several threads */
  void
  testThreads() {
    TcpServer server("localhost", 0);
    auto writer = create(server.getAddress().getPort(), {{"queue-size", "64M"}});
    std::vector<std::thread> threads;
    for(int i = 0 ; i < 4 ; ++i) {
      threads.emplace_back([&writer, i]() { write(*writer, 10000 * i, 10000 * i + 4999); });
    }
    TcpStream peer(accept(server));
    std::vector<int> next = {0, 10000, 20000, 30000}; // the order of each thread is kept
    for(int i = 0 ; i < 20000 ; ++i) {
      const int number = std::stoi(read(peer).value_or("-1"));
      anch::ut::assertThat(number >= 0, "Connection closed after {} messages", i);
      int& expected = next[static_cast<std::size_t>(number / 10000)];
      anch::ut::assertThat(number == expected, "{} instead of {}", number, expected);
      ++expected;
    }
    for(std::thread& thread : threads) {
      thread.join();
    }
  }
  // Connection -

  // Queue +
  /*!
   * Messages are lost when the queue is full, and their number is given: in one or several lines, according to when
   * the sending thread takes the queue
   */
  void
  testFull() {
    constexpr std::string_view LOST = " messages lost: the queue was full";
    const uint16_t port = freePort();
    auto writer = create(port, {{"queue-size", "4K"}});
    write(*writer, 0, 999);
    TcpServer server("localhost", port);
    TcpStream peer(accept(server));
    int received = 0;
    int lost = 0;
    while(received + lost < 1000) {
      const std::string message = read(peer).value_or("connection closed");
      if(message.ends_with(LOST)) {
	lost += std::stoi(message);
      } else {
	anch::ut::assertThat(message == std::to_string(received + lost), "{} received, {} lost, then {}", received, lost,
			     message);
	++received;
      }
    }
    anch::ut::assertThat(received + lost == 1000, "{} received, {} lost", received, lost);
    anch::ut::assertTrue(received > 5 && received < 100, std::to_string(received) + " messages received");
    write(*writer, 0, 9); // nothing is lost any more
    expect(peer, 0, 9);
  }
  // Queue -

  // Stop +
  /*! The queue is sent before the destruction */
  void
  testStop() {
    TcpServer server("localhost", 0);
    auto writer = create(server.getAddress().getPort(), {{"queue-size", "64M"}});
    anch::ut::ThreadErrors errors;
    std::thread reader(errors.wrap([&server]() {
      TcpStream peer(accept(server));
      expect(peer, 0, 49999);
      anch::ut::assertTrue(!read(peer).has_value(), "End of connection expected");
    }));
    write(*writer, 0, 49999);
    writer.reset();
    reader.join();
    errors.rethrow();
  }

  /*! The destruction does not wait for a server which is absent */
  void
  testStopAbsent() {
    auto writer = create(freePort(), {{"retry-delay", "60000"}});
    write(*writer, 0, 9);
    std::this_thread::sleep_for(50ms);
    const auto duration = destroy(std::move(writer));
    anch::ut::assertTrue(duration < 10s, "The destruction waits for the next attempt");
  }

  /*! The destruction does not wait for a server which does not read */
  void
  testStopBlocked() {
    TcpServer server("localhost", 0);
    auto writer = create(server.getAddress().getPort(), {{"queue-size", "64M"}, {"stop-timeout", "300"}});
    const std::string message(100000, 'x');
    for(int i = 0 ; i < 300 ; ++i) {
      writer->write(Record{"test", Level::INFO, message});
    }
    const anch::network::Socket peer = accept(server);
    const auto duration = destroy(std::move(writer));
    anch::ut::assertTrue(duration >= 300ms && duration < 10s, "Unexpected duration of the destruction");
  }

  /*!
   * Write the configuration of an application which logs on its server only, and run it
   *
   * \param name the configuration name
   * \param port the port of the server
   * \param options the other options
   */
  void
  run(const std::string& name, uint16_t port, const std::string& options) {
    std::ofstream(name + ".ini") << "[anch::log.writer.app]\nmodule=logstash\nhost=localhost\nstop-timeout=20000\n"
				 << "port=" << port << '\n' << options
				 << "\n[anch::log.logger]\nwriters=app\nlevel=info\n";
    const std::string command = std::string(ANCH_TEST_LOGSTASH_EXIT) + ' ' + name + " 1000";
    const int status = std::system(command.data());
    anch::ut::assertThat(status == 0, "{}: status {}", command, status);
  }

  /*! Messages logged just before the end of an application, which loads the module */
  void
  testExit() {
    TcpServer server("localhost", 0);
    anch::ut::ThreadErrors errors;
    std::thread reader(errors.wrap([&server]() {
      TcpStream peer(accept(server));
      expect(peer, 0, 999);
    }));
    run("logstash-exit", server.getAddress().getPort(), "");
    reader.join();
    errors.rethrow();
  }
  // Stop -

  // TLS +
  /*!
   * Create a TLS server with the certificate of localhost
   *
   * \return the server
   */
  TlsServer
  tlsServer() {
    TlsServer server(anch::crypto::TlsContext::server({.certificate = "tls/server.pem", .key = "tls/server.key"}),
		     "localhost", 0);
    server.getSocket().setReceiveTimeout(TIMEOUT);
    return server;
  }

  /*! Messages sent over TLS, then connection closed by the server */
  void
  testTls() {
    TlsServer server = tlsServer();
    auto writer = create(server.getAddress().getPort(), {{"tls", "true"}, {"tls-ca", "tls/ca.pem"}});
    for(int i = 0 ; i < 2 ; ++i) {
      write(*writer, 0, 999);
      {
	TlsStream peer = server.accept();
	expect(peer, 0, 999);
      }
      std::this_thread::sleep_for(100ms);
    }
  }

  /*! Nothing is sent to a server whose certificate is refused */
  void
  testTlsRefused() {
    TlsServer server = tlsServer();
    auto writer = create(server.getAddress().getPort(), {{"tls", "true"}, {"tls-ca", "tls/other-ca.pem"}});
    write(*writer, 0, 9);
    for(int i = 0 ; i < 2 ; ++i) { // it tries again
      try {
	TlsStream peer = server.accept();
	std::string line;
	anch::ut::assertTrue(!std::getline(peer, line), "Line sent to an unknown server");
      } catch(const anch::network::IOException&) {
	// Handshake error
      }
    }
  }

  /*! The writers are destroyed after the cleaning of OpenSSL: the last messages have to be sent before */
  void
  testTlsExit() {
    TlsServer server = tlsServer();
    anch::ut::ThreadErrors errors;
    std::thread reader(errors.wrap([&server]() {
      TlsStream peer = server.accept();
      expect(peer, 0, 999);
      std::string line;
      anch::ut::assertTrue(!std::getline(peer, line) && !peer.bad(), "TLS closure expected");
    }));
    run("logstash-tls-exit", server.getAddress().getPort(), "tls=true\ntls-ca=tls/ca.pem");
    reader.join();
    errors.rethrow();
  }
  // TLS -

  /*! Invalid configurations */
  void
  testConfiguration() {
    const auto check = [](const Options& options, std::string_view expected) {
      try {
	create(1, options);
      } catch(const std::invalid_argument& error) {
	anch::ut::assertThat(std::string_view(error.what()).contains(expected),
			     "{} instead of {}", error.what(), expected);
	return;
      }
      anch::ut::fail("Configuration should be refused: " + std::string(expected));
    };
    check({{"host", ""}}, "host is missing");
    check({{"port", ""}}, "invalid port");
    check({{"port", "0"}}, "invalid port");
    check({{"port", "65536"}}, "invalid port");
    check({{"port", "50x"}}, "invalid port");
    check({{"timeout", "0"}}, "invalid timeout");
    check({{"queue-size", "8X"}}, "queue size");
    check({{"format", "pattern"}}, "format");
    check({{"tls-ca", "tls/ca.pem"}}, "tls-ca needs tls=true");
    check({{"tls", "true"}, {"tls-ca", "tls/missing.pem"}}, "invalid TLS configuration");
  }

}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("anch-log-logstash")
    .description("Logstash writer: connection, queue, stop and TLS")
    .add("lines", testLines)
    .add("absent", testAbsent)
    .add("reconnection", testReconnection)
    .add("threads", testThreads)
    .add("full", testFull)
    .add("stop", testStop)
    .add("stop-absent", testStopAbsent)
    .add("stop-blocked", testStopBlocked)
    .add("exit", testExit)
    .add("tls", testTls)
    .add("tls-refused", testTlsRefused)
    .add("tls-exit", testTlsExit)
    .add("configuration", testConfiguration);
}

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
#include "network/tcpServer.hpp"
#include "crypto/tls.hpp"
#include "network/tlsException.hpp"
#include "network/tlsSocket.hpp"
#include "network/tlsStream.hpp"

#include <atomic>
#include <cerrno>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

#include "ut/assert.hpp"
#include "ut/threadErrors.hpp"
#include "ut/unit.hpp"

using anch::crypto::ClientCertificate;
using anch::crypto::TlsContext;
using anch::crypto::TlsError;
using anch::crypto::TlsOptions;
using anch::crypto::TlsVersion;
using anch::network::IOException;
using anch::network::Socket;
using anch::network::TlsException;
using anch::network::TlsServer;
using anch::network::TlsSocket;
using anch::network::TlsStream;

using namespace std::chrono_literals;

// Certificates are created in the test directory by the anch-network-tls-certificates test (fixture), with
// cmake/tls-certificates.sh

namespace {

  /*! Timeout of every blocking reception: a broken test fails instead of hanging */
  constexpr auto TIMEOUT = 30s;

  /*! Certificates directory */
  const std::string DIR = "tls/";

  /*!
   * Server options: certificate of localhost signed by the tests authority
   *
   * \return the options
   */
  TlsOptions
  serverOptions() {
    return TlsOptions{.certificate = DIR + "server.pem", .key = DIR + "server.key"};
  }

  /*!
   * Client options: tests authority
   *
   * \return the options
   */
  TlsOptions
  clientOptions() {
    return TlsOptions{.ca = DIR + "ca.pem"};
  }

  /*!
   * Run a server in a thread: accept one connection and call handler with the stream
   *
   * \param server the server
   * \param errors the thread errors
   * \param handler the handler
   *
   * \return the thread
   */
  template<typename F>
  std::thread
  serve(TlsServer& server, anch::ut::ThreadErrors& errors, F handler) {
    return std::thread(errors.wrap([&server, handler]() mutable {
      Socket socket = server.acceptSocket();
      socket.setReceiveTimeout(TIMEOUT);
      TlsStream peer(TlsSocket(server.getContext(), std::move(socket)));
      handler(peer);
    }));
  }

  /*!
   * Run a server in a thread which accepts one connection and expects its handshake to fail
   *
   * \param server the server
   * \param errors the thread errors
   *
   * \return the thread
   */
  std::thread
  refuse(TlsServer& server, anch::ut::ThreadErrors& errors) {
    return std::thread(errors.wrap([&server]() {
      Socket socket = server.acceptSocket();
      socket.setReceiveTimeout(TIMEOUT);
      try {
	TlsSocket peer(server.getContext(), std::move(socket));
	// TLS 1.3: the client verifies the server after its handshake: wait for its closure
	char data[16];
	while(peer.receive(data, sizeof(data)) > 0) {
	  // Nothing to do
	}
      } catch(const IOException&) {
	// Expected
      }
    }));
  }

  /*!
   * Expect a TLS error
   *
   * \param function the function which has to raise it
   * \param expected the expected errors
   * \param what what is tested
   *
   * \return the error message
   */
  template<typename F>
  std::string
  expectError(F function, std::initializer_list<TlsError> expected, std::string_view what) {
    try {
      function();
    } catch(const TlsException& error) {
      bool found = false;
      for(TlsError code : expected) {
	found = found || error.code() == code;
      }
      anch::ut::assertThat(found, "{}: unexpected error {}", what, error.what());
      return error.what();
    }
    anch::ut::assertThat(false, "{} should raise a TLS exception", what);
    return std::string();
  }

}

void
testEcho() {
  TlsServer server(TlsContext::server(serverOptions()), "127.0.0.1", 0);
  anch::ut::ThreadErrors errors;
  std::string serverVersion;
  std::thread srv = serve(server, errors, [&serverVersion](TlsStream& peer) {
    serverVersion = peer.getSocket().getVersion();
    std::string line;
    while(std::getline(peer, line)) {
      peer << "echo: " << line << '\n';
    }
  });
  {
    TlsStream client(TlsContext::client(clientOptions()), "127.0.0.1", server.getAddress().getPort(), "localhost");
    client.getSocket().setReceiveTimeout(TIMEOUT);
    anch::ut::assertThat(client.getSocket().getVersion() == "TLSv1.3", "Unexpected version {}",
			 client.getSocket().getVersion());
    anch::ut::assertThat(client.getSocket().getPeerSubject() == std::optional<std::string>("CN=localhost"),
			 "Unexpected server subject {}", client.getSocket().getPeerSubject().value_or("none"));
    anch::ut::assertThat(client.getSocket().getAlpn().empty(), "No ALPN protocol expected");
    std::string line;
    for(const char* msg : {"hello", "world", ""}) {
      client << msg << std::endl;
      anch::ut::assertTrue(static_cast<bool>(std::getline(client, line)), "Response expected");
      anch::ut::assertThat(line == std::string("echo: ") + msg, "Response is '{}'", line);
    }
  }
  srv.join();
  errors.rethrow();
  anch::ut::assertThat(serverVersion == "TLSv1.3", "Unexpected server version {}", serverVersion);
}

void
testLarge() {
  // 1 MB with every byte value, small buffer, then TLS closure: the response can still be read
  std::string data(1 << 20, '\0');
  for(std::size_t i = 0 ; i < data.size() ; ++i) {
    data[i] = static_cast<char>(i * 7 % 256);
  }
  TlsServer server(TlsContext::server(serverOptions()), "127.0.0.1", 0);
  anch::ut::ThreadErrors errors;
  std::string received;
  std::thread srv = serve(server, errors, [&received](TlsStream& peer) {
    received.assign(std::istreambuf_iterator<char>(peer), std::istreambuf_iterator<char>()); // until closure
    peer << received.size() << std::endl;
  });
  TlsStream client(TlsContext::client(clientOptions()), "localhost", server.getAddress().getPort(), {}, 1000);
  client.getSocket().setReceiveTimeout(TIMEOUT);
  client.write(data.data(), static_cast<std::streamsize>(data.size()));
  client.shutdown();
  std::size_t size = 0;
  client >> size;
  srv.join();
  errors.rethrow();
  anch::ut::assertThat(size == data.size(), "Server has read {} bytes", size);
  anch::ut::assertTrue(received == data, "Received data differ");
}

void
testEof() {
  TlsServer server(TlsContext::server(serverOptions()), "127.0.0.1", 0);
  anch::ut::ThreadErrors errors;
  std::thread srv = serve(server, errors, [](TlsStream& peer) {
    peer << "last words";
  }); // destroyed: pending data are sent, then TLS closure
  TlsStream client(TlsContext::client(clientOptions()), "localhost", server.getAddress().getPort());
  client.getSocket().setReceiveTimeout(TIMEOUT);
  std::string word;
  client >> word >> word;
  anch::ut::assertThat(word == "words", "Last word is '{}'", word);
  client >> word;
  anch::ut::assertTrue(client.eof() && !client.bad(), "End of stream expected");
  srv.join();
  errors.rethrow();
}

void
testTruncated() {
  // TCP closure without TLS closure
  TlsServer server(TlsContext::server(serverOptions()), "127.0.0.1", 0);
  anch::ut::ThreadErrors errors;
  std::thread srv = std::thread(errors.wrap([&server]() {
    TlsSocket peer(server.getContext(), server.acceptSocket());
    peer.sendAll("data", 4);
    peer.getSocket().close();
  }));
  TlsSocket client = TlsSocket::connect(TlsContext::client(clientOptions()), "localhost",
					server.getAddress().getPort());
  client.setReceiveTimeout(TIMEOUT);
  srv.join();
  errors.rethrow();
  char data[16];
  std::size_t size = client.receive(data, sizeof(data));
  anch::ut::assertThat(size == 4, "Data should be received before closure ; {} bytes", size);
  expectError([&client, &data]() { client.receive(data, sizeof(data)); }, {TlsError::TRUNCATED},
	      "Closure without TLS closure");
}

void
testReceiveTimeout() {
  TlsServer server(TlsContext::server(serverOptions()), "127.0.0.1", 0);
  anch::ut::ThreadErrors errors;
  std::atomic<bool> timedOut = false;
  std::thread srv = serve(server, errors, [&timedOut](TlsStream& peer) {
    while(!timedOut) {
      std::this_thread::sleep_for(10ms);
    }
    peer << "late" << std::endl;
  });
  TlsSocket client = TlsSocket::connect(TlsContext::client(clientOptions()), "localhost",
					server.getAddress().getPort());
  client.setReceiveTimeout(100ms);
  char data[16];
  bool raised = false;
  try {
    client.receive(data, sizeof(data));
  } catch(const IOException& error) {
    raised = (error.code() == std::errc::resource_unavailable_try_again);
  }
  timedOut = true;
  anch::ut::assertThat(raised, "Receive timeout should raise EAGAIN");
  // Still usable after a timeout
  client.setReceiveTimeout(TIMEOUT);
  std::size_t size = client.receive(data, sizeof(data));
  anch::ut::assertThat(std::string_view(data, size) == "late\n", "Unexpected data '{}'", std::string_view(data, size));
  srv.join();
  errors.rethrow();
}

void
testUnknownAuthority() {
  TlsServer server(TlsContext::server(TlsOptions{.certificate = DIR + "other-server.pem",
						 .key = DIR + "other-server.key"}), "127.0.0.1", 0);
  anch::ut::ThreadErrors errors;
  std::thread srv = refuse(server, errors);
  const std::string message = expectError([&server]() {
    TlsSocket::connect(TlsContext::client(clientOptions()), "localhost", server.getAddress().getPort());
  }, {TlsError::VERIFICATION}, "Unknown authority");
  srv.join();
  errors.rethrow();
  anch::ut::assertThat(message.find("certificate") != std::string::npos, "Unexpected message {}", message);

  // Without verification (tests only)
  std::thread accepted = serve(server, errors, [](TlsStream& peer) { peer << "ok" << std::endl; });
  TlsStream client(TlsContext::client(TlsOptions{.verify = false}), "127.0.0.1", server.getAddress().getPort());
  client.getSocket().setReceiveTimeout(TIMEOUT);
  std::string line;
  std::getline(client, line);
  accepted.join();
  errors.rethrow();
  anch::ut::assertThat(line == "ok", "Unverified connection should work ; found '{}'", line);
}

void
testHostName() {
  TlsServer server(TlsContext::server(serverOptions()), "127.0.0.1", 0);
  const uint16_t port = server.getAddress().getPort();
  anch::ut::ThreadErrors errors;
  std::thread srv = refuse(server, errors);
  const std::string message = expectError([port]() {
    TlsSocket::connect(TlsContext::client(clientOptions()), "127.0.0.1", port);
  }, {TlsError::VERIFICATION}, "Address absent from certificate");
  srv.join();
  srv = refuse(server, errors);
  expectError([port]() {
    TlsSocket::connect(TlsContext::client(clientOptions()), "127.0.0.1", port, "other.example");
  }, {TlsError::VERIFICATION}, "Other host name");
  srv.join();
  errors.rethrow();
  anch::ut::assertThat(message.find("IP address mismatch") != std::string::npos, "Unexpected message {}", message);
  bool refused = false;
  try {
    TlsSocket(TlsContext::client(clientOptions()), Socket::connect("127.0.0.1", port, anch::network::SocketType::TCP));
  } catch(const TlsException& error) {
    refused = (error.code() == TlsError::CONFIGURATION);
  }
  anch::ut::assertThat(refused, "Server name should be required to verify the server");
  srv = refuse(server, errors); // connection made above
  srv.join();
}

void
testMutual() {
  TlsOptions options = serverOptions();
  options.ca = DIR + "ca.pem";
  options.clientCertificate = ClientCertificate::REQUIRED;
  TlsServer server(TlsContext::server(options), "127.0.0.1", 0);
  const uint16_t port = server.getAddress().getPort();
  anch::ut::ThreadErrors errors;

  // Without certificate: refused by the server (TLS 1.3: at first reception of the client)
  std::thread srv = refuse(server, errors);
  expectError([port]() {
    TlsSocket client = TlsSocket::connect(TlsContext::client(clientOptions()), "localhost", port);
    client.setReceiveTimeout(TIMEOUT);
    char data[16];
    client.receive(data, sizeof(data));
  }, {TlsError::HANDSHAKE, TlsError::PROTOCOL}, "Missing client certificate");
  srv.join();
  errors.rethrow();

  // With certificate
  std::optional<std::string> subject;
  srv = serve(server, errors, [&subject](TlsStream& peer) {
    subject = peer.getSocket().getPeerSubject();
    peer << "welcome" << std::endl;
  });
  TlsOptions client = clientOptions();
  client.certificate = DIR + "client.pem";
  client.key = DIR + "client.key";
  TlsStream stream(TlsContext::client(client), "localhost", port);
  stream.getSocket().setReceiveTimeout(TIMEOUT);
  std::string line;
  std::getline(stream, line);
  srv.join();
  errors.rethrow();
  anch::ut::assertThat(line == "welcome", "Unexpected answer '{}'", line);
  anch::ut::assertThat(subject == std::optional<std::string>("CN=anch-test-client"), "Unexpected client subject {}",
		       subject.value_or("none"));
}

void
testServerContext() {
  // Contexts errors are tested by anch-crypto (anch::crypto::TlsException)
  bool refused = false;
  try {
    TlsServer server(TlsContext::client(), "127.0.0.1", 0);
  } catch(const std::invalid_argument&) {
    refused = true;
  }
  anch::ut::assertThat(refused, "Server should refuse a client context");
}

void
testNotTls() {
  // TLS client and plain TCP server: handshake failure, no hang
  anch::network::TcpServer server("127.0.0.1", 0);
  anch::ut::ThreadErrors errors;
  std::thread srv = std::thread(errors.wrap([&server]() {
    anch::network::TcpStream peer = server.accept();
    peer << "HTTP/1.1 400 Bad Request\r\n\r\n" << std::flush;
  }));
  expectError([&server]() {
    Socket socket = Socket::connect("127.0.0.1", server.getAddress().getPort(), anch::network::SocketType::TCP);
    socket.setReceiveTimeout(TIMEOUT);
    TlsSocket(TlsContext::client(clientOptions()), std::move(socket), "localhost");
  }, {TlsError::HANDSHAKE}, "Plain TCP server");
  srv.join();
  errors.rethrow();
}

void
testVersion() {
  TlsServer server(TlsContext::server(serverOptions()), "127.0.0.1", 0);
  anch::ut::ThreadErrors errors;
  std::thread srv = serve(server, errors, [](TlsStream& peer) { peer << peer.getSocket().getVersion() << std::endl; });
  TlsOptions options = clientOptions();
  options.minVersion = TlsVersion::TLS_1_3;
  TlsStream client(TlsContext::client(options), "localhost", server.getAddress().getPort());
  client.getSocket().setReceiveTimeout(TIMEOUT);
  std::string line;
  std::getline(client, line);
  srv.join();
  errors.rethrow();
  anch::ut::assertThat(line == "TLSv1.3", "Unexpected version {}", line);
}

void
testAlpn() {
  TlsOptions options = serverOptions();
  options.alpn = {"anch/2", "http/1.1"};
  TlsServer server(TlsContext::server(options), "127.0.0.1", 0);
  const uint16_t port = server.getAddress().getPort();
  anch::ut::ThreadErrors errors;
  std::string selected;
  std::thread srv = serve(server, errors, [&selected](TlsStream& peer) {
    selected = peer.getSocket().getAlpn();
    peer << "ok" << std::endl;
  });
  TlsOptions client = clientOptions();
  client.alpn = {"h2", "http/1.1", "anch/2"};
  TlsStream stream(TlsContext::client(client), "localhost", port);
  stream.getSocket().setReceiveTimeout(TIMEOUT);
  std::string line;
  std::getline(stream, line);
  srv.join();
  errors.rethrow();
  anch::ut::assertThat(selected == "anch/2" && stream.getSocket().getAlpn() == "anch/2",
		       "Server preference expected ; found {} / {}", selected, stream.getSocket().getAlpn());

  // No common protocol
  srv = refuse(server, errors);
  client.alpn = {"h2"};
  expectError([&client, port]() { TlsSocket::connect(TlsContext::client(client), "localhost", port); },
	      {TlsError::HANDSHAKE}, "No common ALPN protocol");
  srv.join();
  errors.rethrow();
}

void
testThreads() {
  // Contexts shared by connections of several threads
  const std::shared_ptr<TlsContext> serverContext = TlsContext::server(serverOptions());
  const std::shared_ptr<TlsContext> clientContext = TlsContext::client(clientOptions());
  TlsServer server(serverContext, "127.0.0.1", 0);
  const uint16_t port = server.getAddress().getPort();
  constexpr int COUNT = 8;
  anch::ut::ThreadErrors errors;
  std::vector<std::thread> threads;
  std::thread acceptor(errors.wrap([&server, &errors, &threads]() {
    for(int i = 0 ; i < COUNT ; ++i) {
      Socket socket = server.acceptSocket();
      threads.emplace_back(errors.wrap([&server, socket = std::move(socket)]() mutable {
	socket.setReceiveTimeout(TIMEOUT);
	TlsStream peer(TlsSocket(server.getContext(), std::move(socket)));
	std::string line;
	std::getline(peer, line);
	peer << line << std::endl;
      }));
    }
  }));
  std::vector<std::thread> clients;
  std::atomic<int> answers = 0;
  for(int i = 0 ; i < COUNT ; ++i) {
    clients.emplace_back(errors.wrap([&clientContext, &answers, port, i]() {
      TlsStream client(clientContext, "localhost", port);
      client.getSocket().setReceiveTimeout(TIMEOUT);
      client << "client " << i << std::endl;
      std::string line;
      std::getline(client, line);
      if(line == "client " + std::to_string(i)) {
	++answers;
      }
    }));
  }
  for(std::thread& client : clients) {
    client.join();
  }
  acceptor.join();
  for(std::thread& thread : threads) {
    thread.join();
  }
  errors.rethrow();
  anch::ut::assertThat(answers == COUNT, "Unexpected answers {}", answers.load());
}

namespace {

  /*!
   * TLS provider of tests: delegates to the default provider and counts the created contexts
   */
  class CountingProvider: public anch::crypto::TlsProvider {
  private:
    /*! Default provider */
    std::shared_ptr<anch::crypto::TlsProvider> _delegate;

  public:
    /*! Created contexts */
    mutable std::atomic<int> contexts = 0;

    explicit CountingProvider(std::shared_ptr<anch::crypto::TlsProvider> delegate): _delegate(std::move(delegate)) {
      // Nothing to do
    }

    std::string name() const override {
      return "counting";
    }

    std::shared_ptr<TlsContext> client(const TlsOptions& options) const override {
      ++contexts;
      return _delegate->client(options);
    }

    std::shared_ptr<TlsContext> server(const TlsOptions& options) const override {
      ++contexts;
      return _delegate->server(options);
    }
  };

}

void
testProvider() {
  // Provider changed at run time: anch-network uses it without rebuilding
  auto provider = std::make_shared<CountingProvider>(anch::crypto::tlsProvider());
  anch::crypto::setTlsProvider(provider);
  try {
    TlsServer server(TlsContext::server(serverOptions()), "127.0.0.1", 0);
    anch::ut::ThreadErrors errors;
    std::thread srv = serve(server, errors, [](TlsStream& peer) { peer << "provided" << std::endl; });
    TlsStream client(TlsContext::client(clientOptions()), "localhost", server.getAddress().getPort());
    client.getSocket().setReceiveTimeout(TIMEOUT);
    std::string line;
    std::getline(client, line);
    srv.join();
    errors.rethrow();
    anch::ut::assertThat(line == "provided", "Unexpected answer '{}'", line);
  } catch(...) {
    anch::crypto::setTlsProvider(nullptr);
    throw;
  }
  anch::crypto::setTlsProvider(nullptr);
  anch::ut::assertThat(provider->contexts == 2, "Provider should create 2 contexts ; found {}",
		       provider->contexts.load());
  anch::ut::assertThat(anch::crypto::tlsProvider()->name() == "OpenSSL", "Default provider should be restored");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH network TLS unit tests")
    .description("Test AnCH network TLS connections (certificates of cmake/tls-certificates.sh)")
    .add("tls-echo", testEcho)
    .add("tls-large", testLarge)
    .add("tls-eof", testEof)
    .add("tls-truncated", testTruncated)
    .add("tls-receive-timeout", testReceiveTimeout)
    .add("tls-unknown-authority", testUnknownAuthority)
    .add("tls-host-name", testHostName)
    .add("tls-mutual", testMutual)
    .add("tls-server-context", testServerContext)
    .add("tls-not-tls", testNotTls)
    .add("tls-version", testVersion)
    .add("tls-alpn", testAlpn)
    .add("tls-threads", testThreads)
    .add("tls-provider", testProvider)
    ;
}

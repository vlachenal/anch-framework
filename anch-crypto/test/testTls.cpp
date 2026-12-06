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
#include "crypto/tls.hpp"

#include <atomic>
#include <cerrno>
#include <deque>
#include <string>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::crypto::ClientCertificate;
using anch::crypto::TlsContext;
using anch::crypto::TlsError;
using anch::crypto::TlsException;
using anch::crypto::TlsOptions;
using anch::crypto::TlsProvider;
using anch::crypto::TlsResult;
using anch::crypto::TlsSession;
using anch::crypto::TlsStatus;
using anch::crypto::TlsTransport;

// TLS API without network: client and server sessions linked by memory pipes, in one thread. Certificates are
// created in the test directory by the crypto-tls-certificates test (fixture), with cmake/tls-certificates.sh

namespace {

  /*! Certificates directory */
  const std::string DIR = "tls/";

  /*!
   * Bytes sent from one side to the other
   */
  struct Pipe {
    /*! Bytes */
    std::deque<std::byte> data;
    /*! \c true when the writer has closed its side */
    bool closed = false;
  };

  /*!
   * Memory transport: reads its input pipe, writes its output pipe ; \c WOULD_BLOCK when there is nothing to read
   */
  class MemoryTransport: public TlsTransport {
  private:
    /*! Input */
    Pipe& _input;
    /*! Output */
    Pipe& _output;

  public:
    /*! System error given by every operation when not \c 0 */
    int failure = 0;

    MemoryTransport(Pipe& input, Pipe& output): _input(input), _output(output) {
      // Nothing to do
    }

    TlsResult read(std::span<std::byte> data) noexcept override {
      if(failure != 0) {
	return TlsResult{TlsStatus::SYSTEM_ERROR, 0, failure};
      }
      if(_input.data.empty()) {
	return TlsResult{_input.closed ? TlsStatus::CLOSED : TlsStatus::WOULD_BLOCK, 0, 0};
      }
      std::size_t size = 0;
      for( ; size < data.size() && !_input.data.empty() ; ++size) {
	data[size] = _input.data.front();
	_input.data.pop_front();
      }
      return TlsResult{TlsStatus::OK, size, 0};
    }

    TlsResult write(std::span<const std::byte> data) noexcept override {
      if(failure != 0) {
	return TlsResult{TlsStatus::SYSTEM_ERROR, 0, failure};
      }
      _output.data.insert(_output.data.end(), data.begin(), data.end());
      return TlsResult{TlsStatus::OK, data.size(), 0};
    }

    /*!
     * Close the output (end of stream for the peer)
     */
    void close() {
      _output.closed = true;
    }
  };

  /*!
   * Client and server sessions linked by memory pipes
   */
  struct Link {
    /*! Client to server */
    Pipe up;
    /*! Server to client */
    Pipe down;
    /*! Client transport */
    MemoryTransport clientTransport{down, up};
    /*! Server transport */
    MemoryTransport serverTransport{up, down};
    /*! Client session */
    std::unique_ptr<TlsSession> client;
    /*! Server session */
    std::unique_ptr<TlsSession> server;

    Link(const std::shared_ptr<TlsContext>& clientContext, const std::shared_ptr<TlsContext>& serverContext,
	 std::string_view serverName = "localhost"):
      client(clientContext->session(clientTransport, serverName)), server(serverContext->session(serverTransport)) {
      // Nothing to do
    }

    /*!
     * Make the handshakes of both sides
     */
    void handshake() {
      bool clientDone = false;
      bool serverDone = false;
      for(int i = 0 ; i < 20 && !(clientDone && serverDone) ; ++i) {
	if(!clientDone) {
	  TlsResult res = client->handshake();
	  anch::ut::assertThat(res.status != TlsStatus::SYSTEM_ERROR, "Client handshake system error");
	  clientDone = (res.status == TlsStatus::OK);
	}
	if(!serverDone) {
	  TlsResult res = server->handshake();
	  anch::ut::assertThat(res.status != TlsStatus::SYSTEM_ERROR, "Server handshake system error");
	  serverDone = (res.status == TlsStatus::OK);
	}
      }
      anch::ut::assertThat(clientDone && serverDone, "Handshake should be done");
    }
  };

  /*!
   * Send a text
   *
   * \param session the session
   * \param text the text
   */
  void
  send(TlsSession& session, std::string_view text) {
    while(!text.empty()) {
      TlsResult res = session.write(std::as_bytes(std::span<const char>(text.data(), text.size())));
      anch::ut::assertThat(res.status == TlsStatus::OK, "Write should succeed");
      text.remove_prefix(res.size);
    }
  }

  /*!
   * Receive what is available
   *
   * \param session the session
   *
   * \return the text, empty when nothing is available
   */
  std::string
  receive(TlsSession& session) {
    std::string res;
    char buffer[4096];
    while(true) {
      TlsResult read = session.read(std::as_writable_bytes(std::span<char>(buffer, sizeof(buffer))));
      if(read.status != TlsStatus::OK) {
	return res;
      }
      res.append(buffer, read.size);
    }
  }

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
	found = found || error.error() == code;
      }
      anch::ut::assertThat(found, "{}: unexpected error {}", what, error.what());
      anch::ut::assertThat(std::error_code(error.error()).category() == anch::crypto::tlsCategory(),
			   "TLS error category expected");
      return error.what();
    }
    anch::ut::assertThat(false, "{} should raise a TLS exception", what);
    return std::string();
  }

  /*!
   * TLS provider of tests: delegates to the default provider and counts the created contexts
   */
  class CountingProvider: public TlsProvider {
  private:
    /*! Default provider */
    std::shared_ptr<TlsProvider> _delegate;

  public:
    /*! Created contexts */
    mutable std::atomic<int> contexts = 0;

    explicit CountingProvider(std::shared_ptr<TlsProvider> delegate): _delegate(std::move(delegate)) {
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
testExchange() {
  std::shared_ptr<TlsContext> serverContext = TlsContext::server(serverOptions());
  std::shared_ptr<TlsContext> clientContext = TlsContext::client(clientOptions());
  anch::ut::assertThat(serverContext->isServer() && !clientContext->isServer(), "Unexpected context roles");
  anch::ut::assertThat(clientContext->isVerifying() && !serverContext->isVerifying(), "Unexpected verification");
  anch::ut::assertThat(clientContext->provider() == "OpenSSL", "Unexpected provider {}", clientContext->provider());
  Link link(clientContext, serverContext);
  link.handshake();
  anch::ut::assertThat(link.client->version() == "TLSv1.3" && link.server->version() == "TLSv1.3",
		       "Unexpected versions {} / {}", link.client->version(), link.server->version());
  anch::ut::assertThat(link.client->peerSubject() == std::optional<std::string>("CN=localhost"),
		       "Unexpected server subject {}", link.client->peerSubject().value_or("none"));
  anch::ut::assertThat(!link.server->peerSubject().has_value(), "No client certificate expected");
  anch::ut::assertThat(link.client->alpn().empty(), "No ALPN protocol expected");

  // Nothing to read: would block, then data in both directions (large data: several records)
  char buffer[16];
  anch::ut::assertThat(link.server->read(std::as_writable_bytes(std::span<char>(buffer, sizeof(buffer)))).status
		       == TlsStatus::WOULD_BLOCK, "Read without data should would block");
  const std::string large(100000, 'x');
  send(*link.client, "hello");
  anch::ut::assertThat(receive(*link.server) == "hello", "Server should receive hello");
  send(*link.server, large);
  anch::ut::assertThat(receive(*link.client) == large, "Client should receive large data");

  // TLS closure: the peer reads CLOSED, the closing side can still read
  anch::ut::assertThat(link.client->shutdown().status == TlsStatus::OK, "Shutdown should succeed");
  anch::ut::assertThat(link.server->read(std::as_writable_bytes(std::span<char>(buffer, sizeof(buffer)))).status
		       == TlsStatus::CLOSED, "Server should read TLS closure");
  send(*link.server, "bye");
  anch::ut::assertThat(receive(*link.client) == "bye", "Client should still read after its closure");
}

void
testVerification() {
  std::shared_ptr<TlsContext> server = TlsContext::server(serverOptions());
  // Unknown authority
  std::shared_ptr<TlsContext> other = TlsContext::client(TlsOptions{.ca = DIR + "other-ca.pem"});
  const std::string message = expectError([&other, &server]() { Link(other, server).handshake(); },
					  {TlsError::VERIFICATION}, "Unknown authority");
  anch::ut::assertThat(message.find("certificate") != std::string::npos, "Unexpected message {}", message);
  // Host name and IP address absent from the certificate
  std::shared_ptr<TlsContext> client = TlsContext::client(clientOptions());
  expectError([&client, &server]() { Link(client, server, "other.example").handshake(); }, {TlsError::VERIFICATION},
	      "Other host name");
  expectError([&client, &server]() { Link(client, server, "127.0.0.1").handshake(); }, {TlsError::VERIFICATION},
	      "Address absent from certificate");
  // Server name required to verify the server
  expectError([&client, &server]() { Link(client, server, ""); }, {TlsError::CONFIGURATION}, "Missing server name");
  // Without verification
  Link unverified(TlsContext::client(TlsOptions{.verify = false}), server, "");
  unverified.handshake();
}

void
testMutual() {
  TlsOptions options = serverOptions();
  options.ca = DIR + "ca.pem";
  options.clientCertificate = ClientCertificate::REQUIRED;
  std::shared_ptr<TlsContext> server = TlsContext::server(options);
  anch::ut::assertThat(server->isVerifying(), "Server should verify clients");
  // Without certificate: refused (TLS 1.3: the server refuses after the client has finished)
  expectError([&server]() {
    Link link(TlsContext::client(clientOptions()), server);
    link.handshake();
  }, {TlsError::HANDSHAKE}, "Missing client certificate");
  // With certificate
  TlsOptions client = clientOptions();
  client.certificate = DIR + "client.pem";
  client.key = DIR + "client.key";
  Link link(TlsContext::client(client), server);
  link.handshake();
  anch::ut::assertThat(link.server->peerSubject() == std::optional<std::string>("CN=anch-test-client"),
		       "Unexpected client subject {}", link.server->peerSubject().value_or("none"));
}

void
testKeyPassword() {
  TlsOptions options = clientOptions();
  options.certificate = DIR + "client.pem";
  options.key = DIR + "client-protected.key";
  options.keyPassword = "anch";
  TlsContext::client(options);
  options.keyPassword = "wrong";
  expectError([&options]() { TlsContext::client(options); }, {TlsError::CONFIGURATION}, "Wrong key password");
  options.keyPassword.reset();
  expectError([&options]() { TlsContext::client(options); }, {TlsError::CONFIGURATION}, "Missing key password");
}

void
testConfiguration() {
  expectError([]() { TlsContext::server(TlsOptions{}); }, {TlsError::CONFIGURATION}, "Server without certificate");
  expectError([]() { TlsContext::client(TlsOptions{.certificate = DIR + "client.pem"}); }, {TlsError::CONFIGURATION},
	      "Certificate without key");
  expectError([]() {
    TlsContext::server(TlsOptions{.certificate = DIR + "server.pem", .key = DIR + "client.key"});
  }, {TlsError::CONFIGURATION}, "Key of another certificate");
  expectError([]() {
    TlsContext::server(TlsOptions{.certificate = DIR + "missing.pem", .key = DIR + "server.key"});
  }, {TlsError::CONFIGURATION}, "Missing certificate file");
  expectError([]() { TlsContext::client(TlsOptions{.ca = DIR + "missing.pem"}); }, {TlsError::CONFIGURATION},
	      "Missing authority file");
  expectError([]() { TlsContext::client(TlsOptions{.alpn = {""}}); }, {TlsError::CONFIGURATION},
	      "Empty ALPN protocol");
  // Authorities directory (hashed names are not required to load it)
  TlsContext::client(TlsOptions{.ca = DIR});
}

void
testAlpn() {
  TlsOptions options = serverOptions();
  options.alpn = {"anch/2", "http/1.1"};
  std::shared_ptr<TlsContext> server = TlsContext::server(options);
  TlsOptions client = clientOptions();
  client.alpn = {"h2", "http/1.1", "anch/2"};
  Link link(TlsContext::client(client), server);
  link.handshake();
  anch::ut::assertThat(link.client->alpn() == "anch/2" && link.server->alpn() == "anch/2",
		       "Server preference expected ; found {} / {}", link.client->alpn(), link.server->alpn());
  client.alpn = {"h2"};
  expectError([&client, &server]() { Link(TlsContext::client(client), server).handshake(); }, {TlsError::HANDSHAKE},
	      "No common ALPN protocol");
}

void
testTruncated() {
  Link link(TlsContext::client(clientOptions()), TlsContext::server(serverOptions()));
  link.handshake();
  send(*link.server, "data");
  link.serverTransport.close(); // end of stream without TLS closure
  char buffer[16];
  TlsResult res = link.client->read(std::as_writable_bytes(std::span<char>(buffer, sizeof(buffer))));
  anch::ut::assertThat(res.status == TlsStatus::OK && std::string_view(buffer, res.size) == "data",
		       "Data should be read before the end of stream");
  expectError([&link, &buffer]() {
    link.client->read(std::as_writable_bytes(std::span<char>(buffer, sizeof(buffer))));
  }, {TlsError::TRUNCATED}, "End of stream without TLS closure");
}

void
testSystemError() {
  Link link(TlsContext::client(clientOptions()), TlsContext::server(serverOptions()));
  link.handshake();
  link.clientTransport.failure = ECONNRESET;
  char buffer[16];
  TlsResult res = link.client->read(std::as_writable_bytes(std::span<char>(buffer, sizeof(buffer))));
  anch::ut::assertThat(res.status == TlsStatus::SYSTEM_ERROR && res.error == ECONNRESET,
		       "Transport error should be given back ; status {}, error {}", static_cast<int>(res.status),
		       res.error);
  // The session is not usable after a system error: another one for writing
  Link other(TlsContext::client(clientOptions()), TlsContext::server(serverOptions()));
  other.handshake();
  other.clientTransport.failure = EPIPE;
  res = other.client->write(std::as_bytes(std::span<const char>("x", 1)));
  anch::ut::assertThat(res.status == TlsStatus::SYSTEM_ERROR && res.error == EPIPE,
		       "Transport error should be given back on write");
}

void
testProvider() {
  anch::ut::assertThat(anch::crypto::tlsProvider()->name() == "OpenSSL", "Default provider should be OpenSSL");
  auto provider = std::make_shared<CountingProvider>(anch::crypto::tlsProvider());
  std::shared_ptr<TlsContext> before = TlsContext::client(clientOptions());
  anch::crypto::setTlsProvider(provider);
  std::shared_ptr<TlsContext> server = TlsContext::server(serverOptions());
  std::shared_ptr<TlsContext> client = TlsContext::client(clientOptions());
  anch::crypto::setTlsProvider(nullptr);
  anch::ut::assertThat(provider->contexts == 2, "Provider should create 2 contexts ; found {}",
		       provider->contexts.load());
  anch::ut::assertThat(anch::crypto::tlsProvider()->name() == "OpenSSL", "Default provider should be restored");
  // Contexts keep working whatever the current provider
  Link(client, server).handshake();
  Link(before, server).handshake();
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH crypto TLS unit tests")
    .description("Test AnCH crypto TLS API without network (certificates of cmake/tls-certificates.sh)")
    .add("tls-exchange", testExchange)
    .add("tls-verification", testVerification)
    .add("tls-mutual", testMutual)
    .add("tls-key-password", testKeyPassword)
    .add("tls-configuration", testConfiguration)
    .add("tls-alpn", testAlpn)
    .add("tls-truncated", testTruncated)
    .add("tls-system-error", testSystemError)
    .add("tls-provider", testProvider)
    ;
}

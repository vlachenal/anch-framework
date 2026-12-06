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
#include <iostream>
#include <memory>
#include <string>
#include <thread>

#include "crypto/tls.hpp"
#include "network/tlsSocket.hpp"
#include "network/tlsStream.hpp"

// TLS fragments of anch-network documentation: built, not run (they need certificates)

void
serverLoop(const std::string& certificate, const std::string& key, bool running) {
  //! [server]
  // Context of anch-crypto (current TLS provider): certificate and key (PEM)
  std::shared_ptr<anch::crypto::TlsContext> context = anch::crypto::TlsContext::server({
      .certificate = certificate,
      .key = key
    });
  anch::network::TlsServer server(context, "", 40443);
  while(running) {
    // Handshake in the connection thread: a client which does not speak TLS does not block the accepting thread
    std::thread([socket = server.acceptSocket(), &server]() mutable {
      anch::network::TlsStream peer(anch::network::TlsSocket(server.getContext(), std::move(socket)));
      std::string line;
      while(std::getline(peer, line)) {
	peer << "echo: " << line << '\n';
      }
    }).detach();
  }
  //! [server]
}

std::string
stream(const std::string& ca) {
  //! [stream]
  std::shared_ptr<anch::crypto::TlsContext> context = anch::crypto::TlsContext::client({.ca = ca});
  anch::network::TlsStream client(context, "localhost", 40443);
  client << "hello" << std::endl;
  std::string line;
  std::getline(client, line);
  //! [stream]
  return line;
}

std::string
socket(const std::string& ca, const std::string& certificate, const std::string& key) {
  //! [socket]
  // Mutual authentication: client certificate ; ALPN protocol
  std::shared_ptr<anch::crypto::TlsContext> context = anch::crypto::TlsContext::client({
      .ca = ca,
      .certificate = certificate,
      .key = key,
      .alpn = {"anch/1"}
    });
  anch::network::TlsSocket socket = anch::network::TlsSocket::connect(context, "server.example", 40443);
  socket.setReceiveTimeout(std::chrono::seconds(30)); // IOException EAGAIN on timeout
  socket.sendAll("ping\n", 5);
  char data[256];
  std::size_t size = socket.receive(data, sizeof(data)); // 0: closed by the server
  //! [socket]
  return std::string(data, size) + socket.getAlpn();
}

int
main(int argc, char** argv) {
  if(argc != 4) {
    std::cerr << "Usage: " << argv[0] << " <ca> <certificate> <key>" << std::endl;
    return 1;
  }
  serverLoop(argv[2], argv[3], false);
  std::cout << stream(argv[1]) << socket(argv[1], argv[2], argv[3]) << std::endl;
  return 0;
}

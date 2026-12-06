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
#include "network/tlsStream.hpp"

#include <stdexcept>
#include <utility>

using anch::network::Address;
using anch::network::Socket;
using anch::network::SocketType;
using anch::crypto::TlsContext;
using anch::network::TlsServer;
using anch::network::TlsSocket;
using anch::network::TlsStream;

// TlsStream +
TlsStream::TlsStream(std::shared_ptr<const TlsContext> context, const std::string& host, uint16_t port,
		     std::string_view serverName, std::size_t bufSize):
  anch::network::TlsSocketHolder{TlsSocket::connect(std::move(context), host, port, serverName)},
  anch::cutils::CIOStream() {
  init(bufSize);
}

TlsStream::TlsStream(TlsSocket&& socket, std::size_t bufSize):
  anch::network::TlsSocketHolder{std::move(socket)},
  anch::cutils::CIOStream() {
  init(bufSize);
}

TlsStream::~TlsStream() noexcept {
  // Pending data are sent by CIOStream destructor, before TlsSocketHolder destructor closes the connection
}

void
TlsStream::init(std::size_t bufSize) {
  setBuffer({
      .data = nullptr,
      .size = bufSize,
      .read = [this](char* data, std::size_t size) -> std::size_t { return _socket.receive(data, size); },
      .write = [this](const char* data, std::size_t size) -> std::size_t { return _socket.send(data, size); }
    });
}

void
TlsStream::shutdown() {
  flush();
  _socket.shutdown();
}

TlsSocket&
TlsStream::getSocket() noexcept {
  return _socket;
}
// TlsStream -

// TlsServer +
TlsServer::TlsServer(std::shared_ptr<const TlsContext> context, const std::string& host, uint16_t port, int backlog):
  _context(std::move(context)), _socket() {
  if(!_context || !_context->isServer()) {
    throw std::invalid_argument("TLS server needs a server context");
  }
  _socket = Socket::bind(host, port, SocketType::TCP);
  _socket.listen(backlog);
}

TlsStream
TlsServer::accept(std::size_t bufSize) {
  return TlsStream(TlsSocket(_context, _socket.accept()), bufSize); // guaranteed copy elision: not movable
}

Socket
TlsServer::acceptSocket(Address* peer) {
  return _socket.accept(peer);
}

Address
TlsServer::getAddress() const {
  return _socket.getLocalAddress();
}

const std::shared_ptr<const TlsContext>&
TlsServer::getContext() const noexcept {
  return _context;
}

Socket&
TlsServer::getSocket() noexcept {
  return _socket;
}
// TlsServer -

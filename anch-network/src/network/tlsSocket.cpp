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
#include "network/tlsSocket.hpp"

#include <cerrno>
#include <stdexcept>
#include <utility>

#include <sys/socket.h>

using anch::crypto::TlsContext;
using anch::crypto::TlsResult;
using anch::crypto::TlsStatus;
using anch::network::IOException;
using anch::network::Socket;
using anch::network::TlsException;
using anch::network::TlsSocket;

namespace anch::network::detail {

  /*!
   * \brief TLS transport over a socket descriptor
   *
   * It sends with \c MSG_NOSIGNAL (no \c SIGPIPE when the peer has closed the connection) and restarts interrupted
   * calls ; the socket timeouts give \ref anch::crypto::TlsStatus::WOULD_BLOCK .
   */
  class SocketTransport: public anch::crypto::TlsTransport {
  private:
    /*! Socket descriptor (owned by the TlsSocket) */
    int _fd;

  public:
    /*!
     * \ref SocketTransport constructor
     *
     * \param fd the socket descriptor
     */
    explicit SocketTransport(int fd) noexcept: _fd(fd) {
      // Nothing to do
    }

    TlsResult read(std::span<std::byte> data) noexcept override {
      ssize_t res;
      do {
	res = ::recv(_fd, data.data(), data.size(), 0);
      } while(res < 0 && errno == EINTR);
      return result(res);
    }

    TlsResult write(std::span<const std::byte> data) noexcept override {
      ssize_t res;
      do {
	res = ::send(_fd, data.data(), data.size(), MSG_NOSIGNAL);
      } while(res < 0 && errno == EINTR);
      return result(res);
    }

  private:
    /*!
     * Result of a system call
     *
     * \param res the system call result
     *
     * \return the TLS result
     */
    static TlsResult result(ssize_t res) noexcept {
      if(res > 0) {
	return TlsResult{TlsStatus::OK, static_cast<std::size_t>(res), 0};
      }
      if(res == 0) {
	return TlsResult{TlsStatus::CLOSED, 0, 0};
      }
      if(errno == EAGAIN || errno == EWOULDBLOCK) {
	return TlsResult{TlsStatus::WOULD_BLOCK, 0, 0};
      }
      return TlsResult{TlsStatus::SYSTEM_ERROR, 0, errno};
    }
  };

}  // anch::network::detail

namespace {

  /*!
   * Call a TLS operation: errors of anch-crypto become \ref TlsException
   *
   * \param function the operation
   *
   * \return its result
   */
  template<typename F>
  TlsResult
  guarded(F function) {
    try {
      return function();
    } catch(const anch::crypto::TlsException& error) {
      throw TlsException(error.what(), error.error());
    }
  }

  /*!
   * Raise the error of a result which is neither done nor closed
   *
   * \param result the result
   * \param operation the operation name
   */
  void
  check(const TlsResult& result, const char* operation) {
    switch(result.status) {
    case TlsStatus::WOULD_BLOCK:
      throw IOException(std::string("TLS ") + operation + " timeout", EAGAIN);
    case TlsStatus::SYSTEM_ERROR:
      throw IOException(std::string("TLS ") + operation, result.error);
    default:
      break;
    }
  }

}

// Constructors +
TlsSocket::TlsSocket(): _context(), _socket(), _transport(), _session() {
  // Nothing to do
}

TlsSocket::TlsSocket(std::shared_ptr<const TlsContext> context, Socket&& socket, std::string_view serverName):
  _context(std::move(context)), _socket(std::move(socket)), _transport(), _session() {
  if(!_context) {
    throw std::invalid_argument("TLS context is required");
  }
  if(!_socket.isOpen()) {
    throw std::invalid_argument("TLS socket needs a connected socket");
  }
  _transport = std::make_unique<anch::network::detail::SocketTransport>(_socket.getDescriptor());
  try {
    guarded([this, serverName]() {
      _session = _context->session(*_transport, serverName);
      return TlsResult{};
    });
    const TlsResult res = guarded([this]() { return _session->handshake(); });
    check(res, "handshake");
  } catch(...) {
    _session.reset();
    throw;
  }
}

TlsSocket::TlsSocket(TlsSocket&& other) noexcept:
  _context(std::move(other._context)), _socket(std::move(other._socket)), _transport(std::move(other._transport)),
  _session(std::move(other._session)) {
  // Nothing to do: the transport refers to the descriptor, which does not change
}
// Constructors -

// Destructor +
TlsSocket::~TlsSocket() noexcept {
  close();
}
// Destructor -

// Operators +
TlsSocket&
TlsSocket::operator=(TlsSocket&& other) noexcept {
  if(this != &other) {
    close();
    _context = std::move(other._context);
    _socket = std::move(other._socket);
    _transport = std::move(other._transport);
    _session = std::move(other._session);
  }
  return *this;
}
// Operators -

// Methods +
TlsSocket
TlsSocket::connect(std::shared_ptr<const TlsContext> context, const std::string& host, uint16_t port,
		   std::string_view serverName) {
  return TlsSocket(std::move(context), Socket::connect(host, port, anch::network::SocketType::TCP),
		   serverName.empty() ? std::string_view(host) : serverName);
}

std::size_t
TlsSocket::send(const char* data, std::size_t size) {
  if(!_session) {
    throw IOException("TLS send on closed socket", EBADF);
  }
  const TlsResult res = guarded([this, data, size]() {
    return _session->write(std::as_bytes(std::span<const char>(data, size)));
  });
  if(res.status == TlsStatus::CLOSED) {
    throw IOException("TLS send: connection closed by peer", EPIPE);
  }
  check(res, "send");
  return res.size;
}

void
TlsSocket::sendAll(const char* data, std::size_t size) {
  while(size > 0) {
    const std::size_t sent = send(data, size);
    data += sent;
    size -= sent;
  }
}

std::size_t
TlsSocket::receive(char* data, std::size_t size) {
  if(!_session) {
    throw IOException("TLS receive on closed socket", EBADF);
  }
  const TlsResult res = guarded([this, data, size]() {
    return _session->read(std::as_writable_bytes(std::span<char>(data, size)));
  });
  if(res.status == TlsStatus::CLOSED) {
    return 0;
  }
  check(res, "receive");
  return res.size;
}

void
TlsSocket::shutdown() {
  if(!_session) {
    throw IOException("TLS shutdown on closed socket", EBADF);
  }
  check(guarded([this]() { return _session->shutdown(); }), "shutdown");
}

void
TlsSocket::close() noexcept {
  _session.reset(); // TLS closure sent when it has not been sent
  _transport.reset();
  _socket.close();
}

void
TlsSocket::setReceiveTimeout(std::chrono::milliseconds timeout) {
  _socket.setReceiveTimeout(timeout);
}

void
TlsSocket::setSendTimeout(std::chrono::milliseconds timeout) {
  _socket.setSendTimeout(timeout);
}
// Methods -

// Accessors +
Socket&
TlsSocket::getSocket() noexcept {
  return _socket;
}

bool
TlsSocket::isOpen() const noexcept {
  return _session != nullptr && _socket.isOpen();
}

std::string
TlsSocket::getVersion() const {
  return _session ? _session->version() : std::string();
}

std::string
TlsSocket::getAlpn() const {
  return _session ? _session->alpn() : std::string();
}

std::optional<std::string>
TlsSocket::getPeerSubject() const {
  return _session ? _session->peerSubject() : std::nullopt;
}
// Accessors -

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
#pragma once

#include "anch-network-export.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>

#include "cutils/iostream.hpp"
#include "network/socket.hpp"
#include "network/tcpStream.hpp"
#include "crypto/tls.hpp"
#include "network/tlsSocket.hpp"

namespace anch::network {

  /*!
   * \brief TLS socket owner base class of \ref TlsStream
   *
   * It is declared as the first base class of \ref TlsStream so that the connection is still opened when the stream
   * buffer sends pending data on destruction.
   *
   * \since 0.3
   */
  struct ANCH_NETWORK_EXPORT TlsSocketHolder {
    /*! The TLS socket */
    anch::network::TlsSocket _socket;
  };

  /*!
   * \brief TLS connection as a \c std::iostream
   *
   * It behaves as \ref TcpStream : written data are buffered and sent when the buffer is full, on \c flush , before
   * reading and on destruction ; end of stream (\c eof ) is reached when the peer has closed the connection (TLS
   * closure) ; errors set \c badbit (\ref IOException or \ref TlsException raised with
   * \c exceptions(std::ios::badbit) ).\n
   * \ref TlsStream can not be copied nor moved.
   *
   * \snippet{trimleft} anch-network/examples/tls.cpp stream
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_NETWORK_EXPORT TlsStream: private anch::network::TlsSocketHolder, public anch::cutils::CIOStream {

    // Constructors +
  public:
    /*!
     * \ref TlsStream constructor: connect to a TLS server
     *
     * \param context the client context
     * \param host the server host name or numeric address
     * \param port the server port
     * \param serverName the name verified in the server certificate (\c host when empty)
     * \param bufSize the buffer size
     *
     * \throw anch::network::TlsException handshake or verification error
     * \throw anch::network::IOException connection error
     */
    TlsStream(std::shared_ptr<const anch::crypto::TlsContext> context, const std::string& host, uint16_t port,
	      std::string_view serverName = {},
	      std::size_t bufSize = anch::network::TcpStream::DEFAULT_BUFFER_SIZE);

    /*!
     * \ref TlsStream constructor: use a TLS connection
     *
     * \param socket the TLS socket
     * \param bufSize the buffer size
     */
    explicit TlsStream(anch::network::TlsSocket&& socket,
		       std::size_t bufSize = anch::network::TcpStream::DEFAULT_BUFFER_SIZE);

    /*!
     * Forbids \ref TlsStream copy constructor
     */
    TlsStream(const TlsStream&) = delete;

    /*!
     * Forbids \ref TlsStream move constructor (the stream buffer refers to the socket)
     */
    TlsStream(TlsStream&&) = delete;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref TlsStream destructor: send pending data and close the connection
     */
    virtual ~TlsStream() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Send pending data and the TLS closure: the peer reaches the end of stream once it has read them, and this
     * stream can still read the response
     *
     * \throw anch::network::IOException system error
     * \throw anch::network::TlsException TLS error
     */
    void shutdown();

    /*!
     * TLS socket getter (timeouts, addresses, negotiated parameters, ...)
     *
     * \return the socket
     */
    anch::network::TlsSocket& getSocket() noexcept;
    // Methods -

  private:
    /*!
     * Initialize stream buffer
     *
     * \param bufSize the buffer size
     */
    void init(std::size_t bufSize);

  };

  /*!
   * \brief TLS server: accept connections as \ref TlsStream
   *
   * \snippet{trimleft} anch-network/examples/tls.cpp server
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_NETWORK_EXPORT TlsServer {

    // Attributes +
  private:
    /*! Server context */
    std::shared_ptr<const anch::crypto::TlsContext> _context;

    /*! The listening socket */
    anch::network::Socket _socket;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref TlsServer constructor: bind and listen
     *
     * \param context the server context
     * \param host the local host name or numeric address (empty for any address)
     * \param port the local port (\c 0 for an ephemeral port: see \ref getAddress )
     * \param backlog the maximum number of pending connections
     *
     * \throw std::invalid_argument the context is not a server context
     * \throw anch::network::IOException bind or listen error
     */
    TlsServer(std::shared_ptr<const anch::crypto::TlsContext> context, const std::string& host, uint16_t port,
	      int backlog = SOMAXCONN);
    // Constructors -

    // Methods +
  public:
    /*!
     * Wait for a connection and make the handshake
     *
     * \param bufSize the stream buffer size
     *
     * \return the connection stream
     *
     * \throw anch::network::TlsException handshake or verification error
     * \throw anch::network::IOException accept error
     */
    anch::network::TlsStream accept(std::size_t bufSize = anch::network::TcpStream::DEFAULT_BUFFER_SIZE);

    /*!
     * Wait for a connection without handshake: the socket can be moved to another thread, which makes the handshake
     * by building a \ref TlsSocket with \ref getContext (a client which does not speak TLS does not block the
     * accepting thread)
     *
     * \param peer if not \c NULL , receives the peer address
     *
     * \return the connected socket
     *
     * \throw anch::network::IOException accept error
     */
    anch::network::Socket acceptSocket(anch::network::Address* peer = NULL);

    /*!
     * Local address getter (useful for ephemeral port)
     *
     * \return the address
     *
     * \throw anch::network::IOException error on \c getsockname
     */
    anch::network::Address getAddress() const;

    /*!
     * Server context getter
     *
     * \return the context
     */
    const std::shared_ptr<const anch::crypto::TlsContext>& getContext() const noexcept;

    /*!
     * Listening socket getter
     *
     * \return the socket
     */
    anch::network::Socket& getSocket() noexcept;
    // Methods -

  };

}  // anch::network

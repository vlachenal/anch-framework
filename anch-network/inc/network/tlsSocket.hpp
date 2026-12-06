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

#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "crypto/tls.hpp"
#include "network/socket.hpp"
#include "network/tlsException.hpp"

namespace anch::network::detail {

  /*!
   * \brief TLS transport over a socket (implementation)
   */
  class SocketTransport;

}  // anch::network::detail

namespace anch::network {

  /*!
   * \brief TLS connection over TCP
   *
   * TLS is made by the current provider of anch-crypto (\ref anch::crypto::TlsContext , OpenSSL by default): the
   * provider can be changed at run time with \ref anch::crypto::setTlsProvider .\n
   * A \ref TlsSocket has the methods of a TCP \ref Socket , with the same semantics: \ref receive returns \c 0 when
   * the peer has closed the connection (TLS closure), a reception timeout raises \ref IOException with \c EAGAIN
   * (a record which is partly received is completed by the next call), system errors raise \ref IOException with
   * \c errno . TLS errors raise \ref TlsException .\n
   * The handshake is made by the constructor (or \ref connect ): client or server according to the context. The
   * socket timeouts apply to the handshake: set them on the \ref Socket before building the \ref TlsSocket .\n
   * A \ref TlsSocket owns its socket: \ref close (or the destructor) sends the TLS closure, then closes it. It can be
   * moved, not copied.
   *
   * \snippet{trimleft} anch-network/examples/tls.cpp socket
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_NETWORK_EXPORT TlsSocket {

    // Attributes +
  private:
    /*! TLS context (kept while the connection lives) */
    std::shared_ptr<const anch::crypto::TlsContext> _context;

    /*! TCP socket */
    anch::network::Socket _socket;

    /*! TLS transport over the socket */
    std::unique_ptr<anch::network::detail::SocketTransport> _transport;

    /*! TLS session (\c nullptr when closed) */
    std::unique_ptr<anch::crypto::TlsSession> _session;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref TlsSocket default constructor (closed socket)
     */
    TlsSocket();

    /*!
     * \ref TlsSocket constructor: handshake on a connected socket
     *
     * \param context the context: a client context for a socket connected to a server, a server context for a
     *        socket accepted by a server
     * \param socket the connected socket
     * \param serverName the server name (client only): sent to the server (SNI, except for an IP address) and
     *        verified in its certificate (host name or IP address) ; required when the context verifies the server
     *
     * \throw anch::network::TlsException handshake or verification error
     * \throw anch::network::IOException system error (connection closed, timeout, ...)
     * \throw std::invalid_argument missing context or socket which is not connected
     */
    TlsSocket(std::shared_ptr<const anch::crypto::TlsContext> context, anch::network::Socket&& socket,
	      std::string_view serverName = {});

    /*!
     * Forbids \ref TlsSocket copy constructor
     */
    TlsSocket(const TlsSocket&) = delete;

    /*!
     * \ref TlsSocket move constructor
     *
     * \param other the socket to move (it is closed afterwards)
     */
    TlsSocket(TlsSocket&& other) noexcept;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref TlsSocket destructor: close the connection
     */
    virtual ~TlsSocket() noexcept;
    // Destructor -

    // Operators +
  public:
    /*!
     * Forbids \ref TlsSocket copy assignment
     */
    TlsSocket& operator=(const TlsSocket&) = delete;

    /*!
     * \ref TlsSocket move assignment (the current connection is closed)
     *
     * \param other the socket to move (it is closed afterwards)
     *
     * \return \c this
     */
    TlsSocket& operator=(TlsSocket&& other) noexcept;
    // Operators -

    // Methods +
  public:
    /*!
     * Connect to a TLS server: TCP connection (every resolved address is tried), then handshake
     *
     * \param context the client context
     * \param host the server host name or numeric address
     * \param port the server port
     * \param serverName the name verified in the server certificate (\c host when empty)
     *
     * \return the connected socket
     *
     * \throw anch::network::TlsException handshake or verification error
     * \throw anch::network::IOException resolution or connection error
     */
    static TlsSocket connect(std::shared_ptr<const anch::crypto::TlsContext> context, const std::string& host,
			     uint16_t port, std::string_view serverName = {});

    /*!
     * Send data (one record at most: less bytes than \c size can be sent)
     *
     * \param data the data
     * \param size the data size
     *
     * \return the number of bytes sent
     *
     * \throw anch::network::IOException system error (\c EAGAIN on timeout, \c EPIPE , ...)
     * \throw anch::network::TlsException TLS error
     */
    std::size_t send(const char* data, std::size_t size);

    /*!
     * Send every data (loop on partial sends)
     *
     * \param data the data
     * \param size the data size
     *
     * \throw anch::network::IOException system error
     * \throw anch::network::TlsException TLS error
     */
    void sendAll(const char* data, std::size_t size);

    /*!
     * Receive data
     *
     * \param data the buffer
     * \param size the buffer size
     *
     * \return the number of bytes received, \c 0 when the peer has closed the connection (TLS closure)
     *
     * \throw anch::network::IOException system error (\c EAGAIN on timeout)
     * \throw anch::network::TlsException TLS error, connection closed without TLS closure
     *        (\ref anch::crypto::TlsError::TRUNCATED )
     */
    std::size_t receive(char* data, std::size_t size);

    /*!
     * Send the TLS closure (\c close_notify ): the peer reaches the end of stream, this side can still receive (as a
     * TCP half-close)
     *
     * \throw anch::network::IOException system error
     * \throw anch::network::TlsException TLS error
     */
    void shutdown();

    /*!
     * Close the connection: send the TLS closure when it has not been sent (errors are ignored), then close the
     * socket (do nothing when already closed)
     */
    void close() noexcept;

    /*!
     * Set receive timeout (\ref receive raises \ref IOException with \c EAGAIN )
     *
     * \param timeout the timeout (\c 0 for no timeout)
     *
     * \throw anch::network::IOException error on \c setsockopt
     */
    void setReceiveTimeout(std::chrono::milliseconds timeout);

    /*!
     * Set send timeout
     *
     * \param timeout the timeout (\c 0 for no timeout)
     *
     * \throw anch::network::IOException error on \c setsockopt
     */
    void setSendTimeout(std::chrono::milliseconds timeout);
    // Methods -

    // Accessors +
  public:
    /*!
     * TCP socket getter (addresses, options, ...): data must not be sent or received with it
     *
     * \return the socket
     */
    anch::network::Socket& getSocket() noexcept;

    /*!
     * Check if socket is opened
     *
     * \return \c true when the connection is opened
     */
    bool isOpen() const noexcept;

    /*!
     * Negotiated protocol version getter
     *
     * \return the version (\c TLSv1.3 , \c TLSv1.2 ), empty when closed
     */
    std::string getVersion() const;

    /*!
     * Negotiated ALPN protocol getter
     *
     * \return the protocol, empty when none has been negotiated
     */
    std::string getAlpn() const;

    /*!
     * Peer certificate subject getter (server certificate for a client, client certificate for a server)
     *
     * \return the subject (RFC 2253: \c CN=localhost ), nothing when the peer has not sent a certificate
     */
    std::optional<std::string> getPeerSubject() const;

    // Accessors -

  };

}  // anch::network

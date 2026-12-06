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

#include "anch-crypto-export.hpp"

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <vector>

#include "crypto/error.hpp"

namespace anch::crypto {

  /*!
   * TLS protocol versions
   *
   * \since 0.3
   */
  enum class TlsVersion {

    /*! TLS 1.2 */
    TLS_1_2,

    /*! TLS 1.3 */
    TLS_1_3,

  };

  /*!
   * Client certificate request of a TLS server
   *
   * \since 0.3
   */
  enum class ClientCertificate {

    /*! No client certificate is requested */
    NONE,

    /*! A client certificate is requested and verified when the client sends one */
    OPTIONAL,

    /*! A valid client certificate is required (mutual authentication) */
    REQUIRED,

  };

  /*!
   * \brief TLS options of a \ref TlsContext
   *
   * Files are PEM files.
   *
   * \since 0.3
   */
  struct ANCH_CRYPTO_EXPORT TlsOptions {

    /*!
     * Trusted authorities: certificates file or directory (hashed names, see \c openssl \c rehash ) ; the system
     * authorities when empty
     */
    std::string ca{};

    /*! Certificate (chain) of this side: required for a server, client certificate for a client */
    std::string certificate{};

    /*! Private key of the certificate */
    std::string key{};

    /*! Password of an encrypted private key */
    std::optional<std::string> keyPassword{};

    /*!
     * \c true (default) to verify the peer: certificate chain and, for a client, server name. Without verification,
     * connections can be intercepted: for tests only. A server which does not verify accepts any client certificate.
     */
    bool verify = true;

    /*! Minimum protocol version */
    anch::crypto::TlsVersion minVersion = anch::crypto::TlsVersion::TLS_1_2;

    /*!
     * ALPN protocols (\c h2 , \c http/1.1 , ...): proposed by a client, accepted by a server (in its preference
     * order) ; none when empty. A server refuses the clients which propose only other protocols.
     */
    std::vector<std::string> alpn{};

    /*! Client certificate request (server only) */
    anch::crypto::ClientCertificate clientCertificate = anch::crypto::ClientCertificate::NONE;

  };

  /*!
   * TLS errors (codes of \ref tlsCategory )
   *
   * \since 0.3
   */
  enum class TlsError {

    /*! Invalid configuration: unreadable certificate or key, wrong key password, key and certificate mismatch, ... */
    CONFIGURATION = 1,

    /*! Handshake failure: the peer does not speak TLS, no common version, cipher or ALPN protocol, ... */
    HANDSHAKE,

    /*! Peer certificate verification failure: unknown authority, host name, expired certificate, ... */
    VERIFICATION,

    /*! TLS protocol error after the handshake (alert of the peer, invalid record, ...) */
    PROTOCOL,

    /*! Connection closed by the peer without TLS closure (\c close_notify ): received data can be truncated */
    TRUNCATED,

  };

  /*!
   * TLS error category
   *
   * \return the category
   *
   * \since 0.3
   */
  ANCH_CRYPTO_EXPORT const std::error_category& tlsCategory() noexcept;

  /*!
   * Make an error code from a TLS error
   *
   * \param error the error
   *
   * \return the error code of \ref tlsCategory
   *
   * \since 0.3
   */
  ANCH_CRYPTO_EXPORT std::error_code make_error_code(anch::crypto::TlsError error) noexcept;

  /*!
   * \brief TLS error raised by a provider
   *
   * Its message holds the provider errors and, for a verification failure, the reason.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_CRYPTO_EXPORT TlsException: public anch::crypto::CryptoError {

    // Attributes +
  private:
    /*! The error */
    anch::crypto::TlsError _error;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref TlsException constructor
     *
     * \param message the error message
     * \param error the error
     */
    TlsException(const std::string& message, anch::crypto::TlsError error);
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref TlsException destructor
     */
    ~TlsException() noexcept override;
    // Destructor -

    // Accessors +
  public:
    /*!
     * Error getter
     *
     * \return the error
     */
    anch::crypto::TlsError error() const noexcept;
    // Accessors -

  };

  /*!
   * Status of a TLS input / output
   *
   * \since 0.3
   */
  enum class TlsStatus {

    /*! Done: \c size bytes transferred */
    OK,

    /*! Nothing to read or no room to write before the timeout of the transport: call again later */
    WOULD_BLOCK,

    /*! Connection closed (end of stream of the transport, TLS closure of the peer for a session) */
    CLOSED,

    /*! System error of the transport (\c error holds the \c errno value) */
    SYSTEM_ERROR,

  };

  /*!
   * \brief Result of a TLS input / output
   *
   * \since 0.3
   */
  struct ANCH_CRYPTO_EXPORT TlsResult {

    /*! Status */
    anch::crypto::TlsStatus status = anch::crypto::TlsStatus::OK;

    /*! Bytes transferred (\ref TlsStatus::OK ) */
    std::size_t size = 0;

    /*! \c errno value (\ref TlsStatus::SYSTEM_ERROR ) */
    int error = 0;

  };

  /*!
   * \brief Transport of TLS records, implemented by the caller (a TCP socket, memory buffers, ...)
   *
   * Its methods never raise exceptions: they are called by the provider library (C code).
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_CRYPTO_EXPORT TlsTransport {

    // Destructor +
  public:
    /*!
     * \ref TlsTransport destructor
     */
    virtual ~TlsTransport() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Read bytes
     *
     * \param data the buffer
     *
     * \return \ref TlsStatus::OK with the bytes read (at least one), \ref TlsStatus::CLOSED at end of stream,
     *         \ref TlsStatus::WOULD_BLOCK or \ref TlsStatus::SYSTEM_ERROR
     */
    virtual anch::crypto::TlsResult read(std::span<std::byte> data) noexcept = 0;

    /*!
     * Write bytes
     *
     * \param data the data
     *
     * \return \ref TlsStatus::OK with the bytes written (at least one), \ref TlsStatus::WOULD_BLOCK or
     *         \ref TlsStatus::SYSTEM_ERROR
     */
    virtual anch::crypto::TlsResult write(std::span<const std::byte> data) noexcept = 0;
    // Methods -

  };

  /*!
   * \brief TLS connection over a transport
   *
   * Created by \ref TlsContext::session , it reads and writes its records with the transport, which has to outlive
   * it. \ref TlsStatus::WOULD_BLOCK results are given back when the transport would block: the operation is called
   * again later. The destructor sends the TLS closure when the handshake is done, the closure has not been sent and
   * no fatal error has occurred (errors are ignored).
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_CRYPTO_EXPORT TlsSession {

    // Destructor +
  public:
    /*!
     * \ref TlsSession destructor
     */
    virtual ~TlsSession() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Make (or continue) the handshake: client or server according to the context
     *
     * \return \ref TlsStatus::OK when done, \ref TlsStatus::WOULD_BLOCK or \ref TlsStatus::SYSTEM_ERROR
     *
     * \throw anch::crypto::TlsException handshake or verification error, connection closed by the peer
     */
    virtual anch::crypto::TlsResult handshake() = 0;

    /*!
     * Read application data
     *
     * \param data the buffer
     *
     * \return \ref TlsStatus::OK with the bytes read, \ref TlsStatus::CLOSED at the TLS closure of the peer,
     *         \ref TlsStatus::WOULD_BLOCK or \ref TlsStatus::SYSTEM_ERROR
     *
     * \throw anch::crypto::TlsException TLS error, connection closed without TLS closure (\ref TlsError::TRUNCATED )
     */
    virtual anch::crypto::TlsResult read(std::span<std::byte> data) = 0;

    /*!
     * Write application data (one record at most: less bytes than given can be written)
     *
     * \param data the data
     *
     * \return \ref TlsStatus::OK with the bytes written, \ref TlsStatus::CLOSED when the peer has closed the
     *         connection, \ref TlsStatus::WOULD_BLOCK or \ref TlsStatus::SYSTEM_ERROR
     *
     * \throw anch::crypto::TlsException TLS error
     */
    virtual anch::crypto::TlsResult write(std::span<const std::byte> data) = 0;

    /*!
     * Send the TLS closure (\c close_notify ): data can still be read (do nothing when already sent)
     *
     * \return \ref TlsStatus::OK , \ref TlsStatus::WOULD_BLOCK or \ref TlsStatus::SYSTEM_ERROR
     *
     * \throw anch::crypto::TlsException TLS error
     */
    virtual anch::crypto::TlsResult shutdown() = 0;
    // Methods -

    // Accessors +
  public:
    /*!
     * Negotiated protocol version getter
     *
     * \return the version (\c TLSv1.3 , \c TLSv1.2 )
     */
    virtual std::string version() const = 0;

    /*!
     * Negotiated ALPN protocol getter
     *
     * \return the protocol, empty when none has been negotiated
     */
    virtual std::string alpn() const = 0;

    /*!
     * Peer certificate subject getter (server certificate for a client, client certificate for a server)
     *
     * \return the subject (RFC 2253: \c CN=localhost ), nothing when the peer has not sent a certificate
     */
    virtual std::optional<std::string> peerSubject() const = 0;
    // Accessors -

  };

  class TlsProvider;

  /*!
   * \brief TLS configuration shared by sessions
   *
   * Certificates and keys are loaded once, by \ref client or \ref server (current provider) or by a provider. A
   * context is shared by sessions of several threads.
   *
   * \snippet{trimleft} anch-crypto/examples/tls.cpp context
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_CRYPTO_EXPORT TlsContext {

    // Destructor +
  public:
    /*!
     * \ref TlsContext destructor
     */
    virtual ~TlsContext() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Create a client context with the current provider (\ref tlsProvider )
     *
     * \param options the options (\c clientCertificate is ignored)
     *
     * \return the context
     *
     * \throw anch::crypto::TlsException invalid configuration (\ref TlsError::CONFIGURATION )
     */
    static std::shared_ptr<anch::crypto::TlsContext> client(const anch::crypto::TlsOptions& options = {});

    /*!
     * Create a server context with the current provider (\ref tlsProvider )
     *
     * \param options the options (\c certificate and \c key are required)
     *
     * \return the context
     *
     * \throw anch::crypto::TlsException invalid configuration (\ref TlsError::CONFIGURATION )
     */
    static std::shared_ptr<anch::crypto::TlsContext> server(const anch::crypto::TlsOptions& options);

    /*!
     * Create a session (the handshake is made by \ref TlsSession::handshake )
     *
     * \param transport the transport (it has to outlive the session)
     * \param serverName the server name (client only): sent to the server (SNI, except for an IP address) and
     *        verified in its certificate (host name or IP address) ; required when the context verifies the server
     *
     * \return the session
     *
     * \throw anch::crypto::TlsException missing server name (\ref TlsError::CONFIGURATION ), provider error
     */
    virtual std::unique_ptr<anch::crypto::TlsSession> session(anch::crypto::TlsTransport& transport,
							      std::string_view serverName = {}) const = 0;
    // Methods -

    // Accessors +
  public:
    /*!
     * Server context getter
     *
     * \return \c true for a server context, \c false for a client one
     */
    virtual bool isServer() const noexcept = 0;

    /*!
     * Peer verification getter
     *
     * \return \c true when the peer is verified
     */
    virtual bool isVerifying() const noexcept = 0;

    /*!
     * Provider name getter
     *
     * \return the name of the provider which has created the context
     */
    virtual std::string provider() const = 0;
    // Accessors -

  };

  /*!
   * \brief TLS implementation
   *
   * The framework libraries (anch-network, messaging drivers, ...) use TLS through \ref TlsContext : the provider is
   * chosen at run time (\ref setTlsProvider ), without rebuilding them. The default provider uses OpenSSL.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_CRYPTO_EXPORT TlsProvider {

    // Destructor +
  public:
    /*!
     * \ref TlsProvider destructor
     */
    virtual ~TlsProvider() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Provider name getter
     *
     * \return the name (\c OpenSSL for the default provider)
     */
    virtual std::string name() const = 0;

    /*!
     * Create a client context
     *
     * \param options the options
     *
     * \return the context
     *
     * \throw anch::crypto::TlsException invalid configuration (\ref TlsError::CONFIGURATION )
     */
    virtual std::shared_ptr<anch::crypto::TlsContext> client(const anch::crypto::TlsOptions& options) const = 0;

    /*!
     * Create a server context
     *
     * \param options the options
     *
     * \return the context
     *
     * \throw anch::crypto::TlsException invalid configuration (\ref TlsError::CONFIGURATION )
     */
    virtual std::shared_ptr<anch::crypto::TlsContext> server(const anch::crypto::TlsOptions& options) const = 0;
    // Methods -

  };

  /*!
   * Current TLS provider getter (thread safe)
   *
   * \return the provider set by \ref setTlsProvider , the OpenSSL provider by default
   *
   * \since 0.3
   */
  ANCH_CRYPTO_EXPORT std::shared_ptr<anch::crypto::TlsProvider> tlsProvider();

  /*!
   * Set the current TLS provider (thread safe): contexts created afterwards use it, existing ones keep theirs
   *
   * \param provider the provider, \c nullptr for the default one (OpenSSL)
   *
   * \since 0.3
   */
  ANCH_CRYPTO_EXPORT void setTlsProvider(std::shared_ptr<anch::crypto::TlsProvider> provider);

}  // anch::crypto

template<>
struct std::is_error_code_enum<anch::crypto::TlsError>: std::true_type {};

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
#include "opensslTls.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <filesystem>

#include <arpa/inet.h>
#include <netinet/in.h>

#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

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
using anch::crypto::TlsVersion;

namespace {

  // Errors +
  /*!
   * Pop OpenSSL errors of the thread
   *
   * \return the errors, separated by \c ;  (empty when there is none)
   */
  std::string
  openSslErrors() {
    std::string res;
    while(unsigned long code = ERR_get_error()) {
      char buffer[256];
      ERR_error_string_n(code, buffer, sizeof(buffer));
      if(!res.empty()) {
	res += "; ";
      }
      res += buffer;
    }
    return res;
  }

  /*!
   * Message with OpenSSL errors of the thread
   *
   * \param message the message
   *
   * \return the message, followed by the OpenSSL errors
   */
  std::string
  withErrors(const std::string& message) {
    const std::string errors = openSslErrors();
    return errors.empty() ? message : message + " (" + errors + ')';
  }

  /*!
   * Configuration error with OpenSSL errors
   *
   * \param message the message
   *
   * \return the exception
   */
  TlsException
  configuration(const std::string& message) {
    return TlsException(withErrors(message), TlsError::CONFIGURATION);
  }
  // Errors -

  // Transport BIO +
  /*!
   * BIO data: transport of a session and its last system error
   */
  struct Channel {
    /*! Transport */
    TlsTransport* transport;
    /*! Last system error of the transport (\c 0 when none) */
    int error;
  };

  /*!
   * Write data with the transport
   *
   * \param bio the BIO
   * \param data the data
   * \param size the data size
   * \param written the bytes written
   *
   * \return \c 1 on success, \c 0 on error (retry flag set when the transport would block)
   */
  int
  bioWrite(BIO* bio, const char* data, std::size_t size, std::size_t* written) {
    BIO_clear_retry_flags(bio);
    Channel* channel = static_cast<Channel*>(BIO_get_data(bio));
    const TlsResult res = channel->transport->write(std::as_bytes(std::span<const char>(data, size)));
    switch(res.status) {
    case TlsStatus::OK:
      *written = res.size;
      return 1;
    case TlsStatus::WOULD_BLOCK:
      BIO_set_retry_write(bio);
      return 0;
    case TlsStatus::CLOSED:
      channel->error = EPIPE;
      return 0;
    case TlsStatus::SYSTEM_ERROR:
      channel->error = (res.error == 0) ? EIO : res.error;
      return 0;
    }
    return 0;
  }

  /*!
   * Read data with the transport
   *
   * \param bio the BIO
   * \param data the buffer
   * \param size the buffer size
   * \param read the bytes read
   *
   * \return \c 1 on success, \c 0 at end of stream or on error (retry flag set when the transport would block)
   */
  int
  bioRead(BIO* bio, char* data, std::size_t size, std::size_t* read) {
    BIO_clear_retry_flags(bio);
    Channel* channel = static_cast<Channel*>(BIO_get_data(bio));
    const TlsResult res = channel->transport->read(std::as_writable_bytes(std::span<char>(data, size)));
    switch(res.status) {
    case TlsStatus::OK:
      *read = res.size;
      return 1;
    case TlsStatus::WOULD_BLOCK:
      BIO_set_retry_read(bio);
      return 0;
    case TlsStatus::CLOSED:
      return 0;
    case TlsStatus::SYSTEM_ERROR:
      channel->error = (res.error == 0) ? EIO : res.error;
      return 0;
    }
    return 0;
  }

  /*!
   * Control operations
   *
   * \param command the operation
   *
   * \return \c 1 for flush, \c 0 otherwise (not supported)
   */
  long
  bioControl(BIO*, int command, long, void*) {
    return (command == BIO_CTRL_FLUSH) ? 1 : 0;
  }

  /*!
   * Transport BIO methods (created once)
   *
   * \return the methods
   */
  const BIO_METHOD*
  transportMethods() {
    static const BIO_METHOD* const methods = []() {
      BIO_METHOD* res = BIO_meth_new(BIO_get_new_index() | BIO_TYPE_SOURCE_SINK, "anch::crypto TLS transport");
      if(res == NULL || BIO_meth_set_write_ex(res, bioWrite) != 1 || BIO_meth_set_read_ex(res, bioRead) != 1
	 || BIO_meth_set_ctrl(res, bioControl) != 1
	 || BIO_meth_set_create(res, [](BIO* bio) { BIO_set_init(bio, 1); return 1; }) != 1) {
	throw TlsException(withErrors("Unable to create TLS transport BIO"), TlsError::CONFIGURATION);
      }
      return res;
    }();
    return methods;
  }
  // Transport BIO -

  // Context callbacks +
  /*!
   * Private key password callback: never prompts on the terminal
   *
   * \param buffer the password buffer
   * \param size the buffer size
   * \param userdata the password (\c std::optional<std::string>* ), \c NULL out of loading
   *
   * \return the password length, \c 0 without password
   */
  int
  passwordCallback(char* buffer, int size, int, void* userdata) {
    const auto* password = static_cast<const std::optional<std::string>*>(userdata);
    if(password == NULL || !password->has_value() || size <= 0) {
      return 0;
    }
    const std::size_t length = std::min((*password)->size(), static_cast<std::size_t>(size));
    std::memcpy(buffer, (*password)->data(), length);
    return static_cast<int>(length);
  }

  /*!
   * Verification callback which accepts every certificate (server without verification of client certificates)
   *
   * \return \c 1
   */
  int
  acceptCertificate(int, X509_STORE_CTX*) {
    return 1;
  }

  /*!
   * ALPN selection of a server: first protocol of the server which is proposed by the client
   *
   * \param out the selected protocol
   * \param outlen the selected protocol length
   * \param in the protocols proposed by the client
   * \param inlen their length
   * \param arg the server protocols (\c std::string* in wire format)
   *
   * \return \c SSL_TLSEXT_ERR_OK , or a fatal alert when there is no common protocol
   */
  int
  selectAlpn(SSL*, const unsigned char** out, unsigned char* outlen, const unsigned char* in, unsigned int inlen,
	     void* arg) {
    const auto* server = static_cast<const std::string*>(arg);
    unsigned char* selected = NULL;
    if(SSL_select_next_proto(&selected, outlen, reinterpret_cast<const unsigned char*>(server->data()),
			      static_cast<unsigned int>(server->size()), in, inlen) != OPENSSL_NPN_NEGOTIATED) {
      return SSL_TLSEXT_ERR_ALERT_FATAL;
    }
    *out = selected;
    return SSL_TLSEXT_ERR_OK;
  }

  /*!
   * ALPN protocols in wire format
   *
   * \param protocols the protocols
   *
   * \return the length and name of each protocol
   */
  std::string
  alpnWire(const std::vector<std::string>& protocols) {
    std::string res;
    for(const std::string& protocol : protocols) {
      if(protocol.empty() || protocol.size() > 255) {
	throw TlsException("Invalid ALPN protocol '" + protocol + "'", TlsError::CONFIGURATION);
      }
      res += static_cast<char>(protocol.size());
      res += protocol;
    }
    return res;
  }

  /*!
   * \c true when a name is an IP address
   *
   * \param name the name
   *
   * \return \c true for an IPv4 or IPv6 address
   */
  bool
  isAddress(const std::string& name) {
    unsigned char buffer[sizeof(in6_addr)];
    return ::inet_pton(AF_INET, name.data(), buffer) == 1 || ::inet_pton(AF_INET6, name.data(), buffer) == 1;
  }
  // Context callbacks -

  class OpenSslContext;

  /*!
   * OpenSSL TLS session
   */
  class OpenSslSession: public TlsSession {
  private:
    /*! Context (kept while the session lives: ALPN protocols of servers) */
    std::shared_ptr<const OpenSslContext> _context;
    /*! Transport and last system error */
    Channel _channel;
    /*! OpenSSL connection */
    SSL* _ssl;
    /*! \c true for a server session */
    bool _server;
    /*! \c true after a fatal error: the TLS closure is not sent */
    bool _broken;

  public:
    /*!
     * \ref OpenSslSession constructor
     *
     * \param context the context
     * \param native the OpenSSL context
     * \param server \c true for a server session
     * \param verify \c true when the peer is verified
     * \param transport the transport
     * \param serverName the server name (client)
     */
    OpenSslSession(std::shared_ptr<const OpenSslContext> context, SSL_CTX* native, bool server, bool verify,
		   TlsTransport& transport, std::string_view serverName):
      _context(std::move(context)), _channel{&transport, 0}, _ssl(NULL), _server(server), _broken(false) {
      const std::string name(serverName);
      if(!server && name.empty() && verify) {
	throw TlsException("TLS server name is required to verify the server", TlsError::CONFIGURATION);
      }
      ERR_clear_error();
      _ssl = SSL_new(native);
      BIO* bio = (_ssl == NULL) ? NULL : BIO_new(transportMethods());
      if(bio == NULL) {
	SSL_free(_ssl);
	throw TlsException(withErrors("Unable to create TLS session"), TlsError::CONFIGURATION);
      }
      BIO_set_data(bio, &_channel);
      SSL_set_bio(_ssl, bio, bio);
      if(server || name.empty()) {
	return;
      }
      const bool address = isAddress(name);
      bool valid = address || SSL_set_tlsext_host_name(_ssl, name.data()) == 1;
      if(valid && verify) {
	X509_VERIFY_PARAM* param = SSL_get0_param(_ssl);
	valid = (address ? X509_VERIFY_PARAM_set1_ip_asc(param, name.data())
		 : X509_VERIFY_PARAM_set1_host(param, name.data(), name.size())) == 1;
      }
      if(!valid) {
	SSL_free(_ssl);
	throw TlsException(withErrors("Invalid TLS server name '" + name + "'"), TlsError::CONFIGURATION);
      }
    }

    OpenSslSession(const OpenSslSession&) = delete;

    /*!
     * \ref OpenSslSession destructor: sends the TLS closure when it has not been sent
     */
    ~OpenSslSession() noexcept override {
      if(!_broken && SSL_is_init_finished(_ssl) && (SSL_get_shutdown(_ssl) & SSL_SENT_SHUTDOWN) == 0) {
	_channel.error = 0;
	SSL_shutdown(_ssl); // best effort
      }
      ERR_clear_error();
      SSL_free(_ssl);
    }

    TlsResult handshake() override {
      start();
      const int res = _server ? SSL_accept(_ssl) : SSL_connect(_ssl);
      return (res == 1) ? TlsResult{} : failure(res, "handshake", true);
    }

    TlsResult read(std::span<std::byte> data) override {
      if(data.empty()) {
	return TlsResult{};
      }
      start();
      std::size_t size = 0;
      const int res = SSL_read_ex(_ssl, data.data(), data.size(), &size);
      return (res == 1) ? TlsResult{TlsStatus::OK, size, 0} : failure(res, "receive", false);
    }

    TlsResult write(std::span<const std::byte> data) override {
      if(data.empty()) {
	return TlsResult{};
      }
      start();
      std::size_t size = 0;
      const int res = SSL_write_ex(_ssl, data.data(), data.size(), &size);
      return (res == 1) ? TlsResult{TlsStatus::OK, size, 0} : failure(res, "send", false);
    }

    TlsResult shutdown() override {
      if((SSL_get_shutdown(_ssl) & SSL_SENT_SHUTDOWN) != 0) {
	return TlsResult{};
      }
      start();
      const int res = SSL_shutdown(_ssl);
      return (res >= 0) ? TlsResult{} : failure(res, "shutdown", false);
    }

    std::string version() const override {
      return SSL_get_version(_ssl);
    }

    std::string alpn() const override {
      const unsigned char* protocol = NULL;
      unsigned int length = 0;
      SSL_get0_alpn_selected(_ssl, &protocol, &length);
      return (protocol == NULL) ? std::string() : std::string(reinterpret_cast<const char*>(protocol), length);
    }

    std::optional<std::string> peerSubject() const override {
      X509* certificate = SSL_get1_peer_certificate(_ssl);
      if(certificate == NULL) {
	return std::nullopt;
      }
      std::string res;
      BIO* bio = BIO_new(BIO_s_mem());
      if(bio != NULL && X509_NAME_print_ex(bio, X509_get_subject_name(certificate), 0, XN_FLAG_RFC2253) >= 0) {
	char* data = NULL;
	const long length = BIO_get_mem_data(bio, &data);
	if(length > 0) {
	  res.assign(data, static_cast<std::size_t>(length));
	}
      }
      BIO_free(bio);
      X509_free(certificate);
      return res;
    }

  private:
    /*!
     * Prepare an operation: clear errors of the thread and of the transport
     */
    void start() noexcept {
      ERR_clear_error();
      _channel.error = 0;
    }

    /*!
     * Result or error of a failed operation
     *
     * \param result the OpenSSL result
     * \param operation the operation name
     * \param handshake \c true for the handshake
     *
     * \return the result (would block, closed, system error)
     *
     * \throw anch::crypto::TlsException TLS error
     */
    TlsResult failure(int result, const char* operation, bool handshake) {
      const int error = SSL_get_error(_ssl, result);
      switch(error) {
      case SSL_ERROR_WANT_READ:
      case SSL_ERROR_WANT_WRITE:
	ERR_clear_error();
	return TlsResult{TlsStatus::WOULD_BLOCK, 0, 0};
      case SSL_ERROR_ZERO_RETURN:
	ERR_clear_error();
	return TlsResult{TlsStatus::CLOSED, 0, 0};
      case SSL_ERROR_SYSCALL:
	_broken = true;
	if(ERR_peek_error() == 0) {
	  if(_channel.error != 0) {
	    return TlsResult{TlsStatus::SYSTEM_ERROR, 0, _channel.error};
	  }
	  if(handshake) {
	    throw TlsException("TLS handshake failure: connection closed by peer", TlsError::HANDSHAKE);
	  }
	  throw TlsException(std::string("TLS ") + operation + ": connection closed without TLS closure",
			     TlsError::TRUNCATED);
	}
	break;
      default:
	_broken = true;
	break;
      }
      if(handshake) {
	const long verification = SSL_get_verify_result(_ssl);
	if(verification != X509_V_OK) {
	  ERR_clear_error();
	  throw TlsException(std::string("TLS peer verification failure: ")
			     + X509_verify_cert_error_string(verification), TlsError::VERIFICATION);
	}
	throw TlsException(withErrors("TLS handshake failure"), TlsError::HANDSHAKE);
      }
      if(ERR_GET_REASON(ERR_peek_error()) == SSL_R_UNEXPECTED_EOF_WHILE_READING) {
	ERR_clear_error();
	throw TlsException(std::string("TLS ") + operation + ": connection closed without TLS closure",
			   TlsError::TRUNCATED);
      }
      throw TlsException(withErrors(std::string("TLS ") + operation + " error"), TlsError::PROTOCOL);
    }
  };

  /*!
   * OpenSSL TLS context
   */
  class OpenSslContext: public TlsContext, public std::enable_shared_from_this<OpenSslContext> {
  private:
    /*! OpenSSL context */
    SSL_CTX* _context;
    /*! \c true for a server context */
    bool _server;
    /*! \c true when the peer is verified */
    bool _verify;
    /*! Accepted ALPN protocols of a server (wire format) */
    std::string _alpn;

  public:
    /*!
     * \ref OpenSslContext constructor
     *
     * \param options the options
     * \param server \c true for a server context
     */
    OpenSslContext(const TlsOptions& options, bool server): _context(NULL), _server(server), _verify(false), _alpn() {
      ERR_clear_error();
      _context = SSL_CTX_new(server ? TLS_server_method() : TLS_client_method());
      if(_context == NULL) {
	throw configuration("Unable to create TLS context");
      }
      try {
	configure(options);
      } catch(...) {
	SSL_CTX_free(_context);
	throw;
      }
    }

    OpenSslContext(const OpenSslContext&) = delete;

    /*!
     * \ref OpenSslContext destructor
     */
    ~OpenSslContext() noexcept override {
      SSL_CTX_free(_context);
    }

    std::unique_ptr<TlsSession> session(TlsTransport& transport, std::string_view serverName) const override {
      return std::make_unique<OpenSslSession>(shared_from_this(), _context, _server, _verify, transport, serverName);
    }

    bool isServer() const noexcept override {
      return _server;
    }

    bool isVerifying() const noexcept override {
      return _verify;
    }

    std::string provider() const override {
      return "OpenSSL";
    }

  private:
    /*!
     * Configure the context
     *
     * \param options the options
     */
    void configure(const TlsOptions& options) {
      if(SSL_CTX_set_min_proto_version(_context, options.minVersion == TlsVersion::TLS_1_3 ? TLS1_3_VERSION
				       : TLS1_2_VERSION) != 1) {
	throw configuration("Unable to set TLS minimum version");
      }
      // Partial writes: one record at most by write ; retried writes after a timeout
      SSL_CTX_set_mode(_context, SSL_MODE_ENABLE_PARTIAL_WRITE | SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER);
      const bool checkPeer = _server ? (options.clientCertificate != ClientCertificate::NONE) : options.verify;
      _verify = checkPeer && options.verify;
      // Trusted authorities +
      if(options.ca.empty()) {
	if(checkPeer && SSL_CTX_set_default_verify_paths(_context) != 1) {
	  throw configuration("Unable to load system certificate authorities");
	}
      } else if(std::filesystem::is_directory(options.ca)) {
	if(SSL_CTX_load_verify_locations(_context, NULL, options.ca.data()) != 1) {
	  throw configuration("Unable to load certificate authorities of " + options.ca);
	}
      } else {
	if(SSL_CTX_load_verify_locations(_context, options.ca.data(), NULL) != 1) {
	  throw configuration("Unable to load certificate authorities of " + options.ca);
	}
	if(_server && checkPeer) {
	  // Authorities sent to clients in the certificate request
	  STACK_OF(X509_NAME)* names = SSL_load_client_CA_file(options.ca.data());
	  if(names != NULL) {
	    SSL_CTX_set_client_CA_list(_context, names);
	  }
	}
      }
      // Trusted authorities -
      // Certificate +
      if(options.certificate.empty() != options.key.empty()) {
	throw TlsException("TLS certificate and key go together", TlsError::CONFIGURATION);
      }
      if(_server && options.certificate.empty()) {
	throw TlsException("TLS server needs a certificate and its key", TlsError::CONFIGURATION);
      }
      if(!options.certificate.empty()) {
	SSL_CTX_set_default_passwd_cb(_context, passwordCallback);
	SSL_CTX_set_default_passwd_cb_userdata(_context,
					       const_cast<std::optional<std::string>*>(&options.keyPassword));
	const bool loaded = SSL_CTX_use_certificate_chain_file(_context, options.certificate.data()) == 1
	  && SSL_CTX_use_PrivateKey_file(_context, options.key.data(), SSL_FILETYPE_PEM) == 1;
	SSL_CTX_set_default_passwd_cb_userdata(_context, NULL);
	if(!loaded) {
	  throw configuration("Unable to load TLS certificate " + options.certificate + " and key " + options.key);
	}
	if(SSL_CTX_check_private_key(_context) != 1) {
	  throw configuration("TLS key " + options.key + " does not match certificate " + options.certificate);
	}
      }
      // Certificate -
      // Verification +
      if(_server) {
	switch(options.clientCertificate) {
	case ClientCertificate::NONE:
	  SSL_CTX_set_verify(_context, SSL_VERIFY_NONE, NULL);
	  break;
	case ClientCertificate::OPTIONAL:
	  SSL_CTX_set_verify(_context, SSL_VERIFY_PEER, options.verify ? NULL : acceptCertificate);
	  break;
	case ClientCertificate::REQUIRED:
	  SSL_CTX_set_verify(_context, SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT,
			     options.verify ? NULL : acceptCertificate);
	  break;
	}
	// Sessions resumed with verified client certificates
	static constexpr unsigned char SESSION_CONTEXT[] = "anch::crypto";
	SSL_CTX_set_session_id_context(_context, SESSION_CONTEXT, sizeof(SESSION_CONTEXT) - 1);
      } else {
	SSL_CTX_set_verify(_context, options.verify ? SSL_VERIFY_PEER : SSL_VERIFY_NONE, NULL);
      }
      // Verification -
      // ALPN +
      if(!options.alpn.empty()) {
	_alpn = alpnWire(options.alpn);
	if(_server) {
	  SSL_CTX_set_alpn_select_cb(_context, selectAlpn, &_alpn);
	} else if(SSL_CTX_set_alpn_protos(_context, reinterpret_cast<const unsigned char*>(_alpn.data()),
					  static_cast<unsigned int>(_alpn.size())) != 0) {
	  throw configuration("Unable to set ALPN protocols");
	}
      }
      // ALPN -
    }
  };

  /*!
   * OpenSSL TLS provider
   */
  class OpenSslProvider: public TlsProvider {
  public:
    std::string name() const override {
      return "OpenSSL";
    }

    std::shared_ptr<TlsContext> client(const TlsOptions& options) const override {
      return std::make_shared<OpenSslContext>(options, false);
    }

    std::shared_ptr<TlsContext> server(const TlsOptions& options) const override {
      return std::make_shared<OpenSslContext>(options, true);
    }
  };

}

std::shared_ptr<TlsProvider>
anch::crypto::openssl::makeTlsProvider() {
  return std::make_shared<OpenSslProvider>();
}

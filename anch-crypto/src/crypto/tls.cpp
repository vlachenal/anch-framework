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

#include "crypto/detail/opensslTls.hpp"

#include <mutex>

using anch::crypto::TlsContext;
using anch::crypto::TlsError;
using anch::crypto::TlsException;
using anch::crypto::TlsOptions;
using anch::crypto::TlsProvider;
using anch::crypto::TlsSession;
using anch::crypto::TlsTransport;

namespace {

  /*!
   * \brief TLS error category
   */
  class TlsCategory: public std::error_category {
  public:
    const char* name() const noexcept override {
      return "tls";
    }

    std::string message(int code) const override {
      switch(static_cast<TlsError>(code)) {
      case TlsError::CONFIGURATION:
	return "invalid TLS configuration";
      case TlsError::HANDSHAKE:
	return "TLS handshake failure";
      case TlsError::VERIFICATION:
	return "TLS peer verification failure";
      case TlsError::PROTOCOL:
	return "TLS protocol error";
      case TlsError::TRUNCATED:
	return "connection closed without TLS closure";
      }
      return "unknown TLS error";
    }
  };

  /*! Current provider lock */
  std::mutex providerMutex;

  /*! Current provider (\c nullptr : default provider, created at first use) */
  std::shared_ptr<TlsProvider> currentProvider;

}

const std::error_category&
anch::crypto::tlsCategory() noexcept {
  static const TlsCategory category;
  return category;
}

std::error_code
anch::crypto::make_error_code(TlsError error) noexcept {
  return std::error_code(static_cast<int>(error), anch::crypto::tlsCategory());
}

// TlsException +
TlsException::TlsException(const std::string& message, TlsError error):
  anch::crypto::CryptoError(message), _error(error) {
  // Nothing to do
}

TlsException::~TlsException() noexcept {
  // Nothing to do
}

TlsError
TlsException::error() const noexcept {
  return _error;
}
// TlsException -

// Interfaces +
TlsTransport::~TlsTransport() noexcept {
  // Nothing to do
}

TlsSession::~TlsSession() noexcept {
  // Nothing to do
}

TlsContext::~TlsContext() noexcept {
  // Nothing to do
}

TlsProvider::~TlsProvider() noexcept {
  // Nothing to do
}
// Interfaces -

// Provider +
std::shared_ptr<TlsProvider>
anch::crypto::tlsProvider() {
  std::lock_guard<std::mutex> lock(providerMutex);
  if(!currentProvider) {
    currentProvider = anch::crypto::openssl::makeTlsProvider();
  }
  return currentProvider;
}

void
anch::crypto::setTlsProvider(std::shared_ptr<TlsProvider> provider) {
  std::lock_guard<std::mutex> lock(providerMutex);
  currentProvider = std::move(provider);
}

std::shared_ptr<TlsContext>
TlsContext::client(const TlsOptions& options) {
  return anch::crypto::tlsProvider()->client(options);
}

std::shared_ptr<TlsContext>
TlsContext::server(const TlsOptions& options) {
  return anch::crypto::tlsProvider()->server(options);
}
// Provider -

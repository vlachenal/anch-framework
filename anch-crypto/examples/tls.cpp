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

#include "crypto/tls.hpp"

// TLS API of anch-crypto: contexts and providers (no connection: see anch-network TlsSocket)

namespace {

  //! [provider]
  // Provider which logs the created contexts and delegates to another one
  class LoggingProvider: public anch::crypto::TlsProvider {
  private:
    std::shared_ptr<anch::crypto::TlsProvider> _delegate;

  public:
    explicit LoggingProvider(std::shared_ptr<anch::crypto::TlsProvider> delegate): _delegate(std::move(delegate)) {
    }

    std::string name() const override {
      return "logging " + _delegate->name();
    }

    std::shared_ptr<anch::crypto::TlsContext> client(const anch::crypto::TlsOptions& options) const override {
      std::cout << "client context" << std::endl;
      return _delegate->client(options);
    }

    std::shared_ptr<anch::crypto::TlsContext> server(const anch::crypto::TlsOptions& options) const override {
      std::cout << "server context" << std::endl;
      return _delegate->server(options);
    }
  };
  //! [provider]

}

int
main() {
  //! [context]
  // Client: system authorities, server verified ; server: anch::crypto::TlsContext::server with certificate and key
  std::shared_ptr<anch::crypto::TlsContext> context = anch::crypto::TlsContext::client({
      .minVersion = anch::crypto::TlsVersion::TLS_1_3,
      .alpn = {"h2", "http/1.1"}
    });
  //! [context]
  //! [set-provider]
  // At run time: contexts created afterwards (by the application or the framework libraries) use the new provider
  anch::crypto::setTlsProvider(std::make_shared<LoggingProvider>(anch::crypto::tlsProvider()));
  std::shared_ptr<anch::crypto::TlsContext> logged = anch::crypto::TlsContext::client({.verify = false});
  anch::crypto::setTlsProvider(nullptr); // default provider (OpenSSL)
  //! [set-provider]
  std::cout << context->provider() << ' ' << anch::crypto::tlsProvider()->name() << std::endl;
  return context->isVerifying() && !logged->isVerifying() ? 0 : 1;
}

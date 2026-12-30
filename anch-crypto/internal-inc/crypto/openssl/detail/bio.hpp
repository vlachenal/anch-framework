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

#include "crypto/tls.hpp"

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

namespace anch::crypto::openssl::detail {

  /*!
   * Message with OpenSSL errors of the thread
   *
   * \param message the message
   *
   * \return the message, followed by the OpenSSL errors
   */
  std::string
  withErrors(const std::string& message);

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
   * Transport BIO methods (created once)
   *
   * \return the methods
   */
  const BIO_METHOD*
  transportMethods();

}

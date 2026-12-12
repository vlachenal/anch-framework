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

#include <map>
#include <optional>
#include <string>

#include "crypto/tls.hpp"

namespace anch::network {

  /*!
   * First TLS parameter of a configuration: key which starts with \c tls- (a configuration without TLS refuses them)
   *
   * \param parameters the configuration parameters
   *
   * \return the key of the first TLS parameter, \c std::nullopt without TLS parameter
   *
   * \since 0.4
   */
  ANCH_NETWORK_EXPORT std::optional<std::string>
  tlsParameter(const std::map<std::string, std::string, std::less<>>& parameters);

  /*!
   * TLS options of a client from configuration parameters (drivers of anch-msg and anch-cache):
   * - \c tls-ca : trusted authorities (file or directory), the system ones by default ;
   * - \c tls-cert and \c tls-key : client certificate and its private key (together) ;
   * - \c tls-key-password : password of an encrypted private key (with \c tls-key ) ;
   * - \c tls-verify : \c true (default) or \c false (no verification of the server: for tests only).
   *
   * \param parameters the configuration parameters
   *
   * \return the TLS options
   *
   * \throw std::invalid_argument invalid parameters (the message is the reason, without the configuration name)
   *
   * \since 0.4
   */
  ANCH_NETWORK_EXPORT anch::crypto::TlsOptions
  tlsOptions(const std::map<std::string, std::string, std::less<>>& parameters);

}  // anch::network

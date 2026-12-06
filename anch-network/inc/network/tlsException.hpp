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

#include <string>

#include "crypto/tls.hpp"
#include "network/ioException.hpp"

namespace anch::network {

  /*!
   * \brief TLS error of a connection
   *
   * Its \c code() belongs to \ref anch::crypto::tlsCategory (\ref anch::crypto::TlsError values: compare with
   * \c error.code() \c == \c anch::crypto::TlsError::VERIFICATION ) ; its message holds the errors of the TLS
   * provider and, for a verification failure, the reason. It is an \ref IOException : code which handles network
   * errors handles TLS ones. System errors (connection reset, timeout, ...) are raised as \ref IOException with
   * \c errno .
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_NETWORK_EXPORT TlsException: public anch::network::IOException {

  public:
    // Constructors +
    /*!
     * \ref TlsException constructor
     *
     * \param message the error message
     * \param error the error
     */
    TlsException(const std::string& message, anch::crypto::TlsError error);
    // Constructors -

    // Destructor +
    /*!
     * \ref TlsException destructor
     */
    virtual ~TlsException() noexcept;
    // Destructor -

  };

}  // anch::network

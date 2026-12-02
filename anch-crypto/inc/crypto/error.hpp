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

#include <stdexcept>
#include <string>


namespace anch::crypto {

  /*!
   * \brief Cryptographic backend failure
   *
   * Thrown when a backend fails (unavailable algorithm, internal error, random generator failure, ...). Wrong
   * arguments raise \c std::invalid_argument and failed authentications are values ( \ref AeadError , \ref Mac::verify ).
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_CRYPTO_EXPORT CryptoError: public std::runtime_error {

    // Constructors +
  public:
    /*!
     * \ref CryptoError constructor
     *
     * \param message the error message
     */
    explicit CryptoError(const std::string& message);
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref CryptoError destructor
     */
    ~CryptoError() noexcept override;
    // Destructor -

  };

}  // anch::crypto

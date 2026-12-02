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

#include <cstddef>
#include <span>

#include "crypto/backend.hpp"
#include "crypto/openssl.hpp"


namespace anch::crypto {

  /*!
   * Fill bytes with cryptographically secure random bytes (keys, nonces, salts, tokens)
   *
   * \tparam B the backend
   *
   * \param output the bytes to fill
   *
   * \throw CryptoError the generator failed
   *
   * \since 0.3
   */
  template<typename B = DefaultBackend>
  requires RandomBackend<B>
  inline void
  randomBytes(std::span<std::byte> output) {
    B::random(output);
  }

}  // anch::crypto

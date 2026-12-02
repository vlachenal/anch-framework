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

#include "crypto/algorithms.hpp"
#include "crypto/backend.hpp"
#include "crypto/openssl.hpp"
#include "crypto/secretKey.hpp"


namespace anch::crypto {

  /*!
   * \brief Key derivation function
   *
   * Derives keys from a secret: several independent keys (one per \c info ) from a single secret, or a key from a
   * shared secret.
   *
   * \tparam A the algorithm ( \ref Hkdf )
   * \tparam B the backend ( \ref OpenSSL by default)
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  template<typename A, typename B = DefaultBackend>
  requires KdfBackend<B, A>
  class Kdf {

    // Constructors +
  public:
    /*! Only static methods */
    Kdf() = delete;
    // Constructors -

    // Methods +
  public:
    /*!
     * Derive a key
     *
     * \param secret the secret
     * \param size the derived key size (HKDF: at most 255 times the digest size)
     * \param salt the salt (optional: random, not secret)
     * \param info the context of the key (optional: its usage, to derive different keys from one secret)
     *
     * \return the derived key
     *
     * \throw CryptoError the backend failed (size too large)
     */
    static SecretKey derive(const SecretKey& secret,
			    std::size_t size,
			    std::span<const std::byte> salt = {},
			    std::span<const std::byte> info = {});
    // Methods -

  };

}  // anch::crypto

#include "crypto/impl/kdf.hpp"

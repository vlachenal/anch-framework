/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2026 Vincent Lachenal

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
#include <string_view>
#include <vector>

#include "crypto/algorithms.hpp"
#include "crypto/backend.hpp"
#include "crypto/keys.hpp"
#include "crypto/openssl.hpp"


namespace anch::crypto {

  /*!
   * \brief Signature with an asymmetric algorithm
   *
   * Signs data with a \ref PrivateKey and verifies signatures with the \ref PublicKey : \ref RsaPkcs1 ,
   * \ref RsaPss , \ref Ecdsa (signatures \c r||s ) and \ref Ed25519 . The key type must be the key type of the
   * algorithm.
   * \snippet{trimleft} anch-crypto/examples/api.cpp signature
   *
   * \tparam A the algorithm
   * \tparam B the backend ( \ref OpenSSL by default)
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  template<typename A, typename B = DefaultBackend>
  requires SignatureBackend<B, A>
  struct Signature {

    /*!
     * Sign data
     *
     * \param key the private key
     * \param data the data
     *
     * \return the signature
     *
     * \throw std::invalid_argument the key type is not the key type of the algorithm
     * \throw CryptoError the backend failed
     */
    static std::vector<std::byte> sign(const PrivateKey<B>& key, std::span<const std::byte> data);

    /*!
     * Sign a text (without terminating null character)
     *
     * \param key the private key
     * \param data the text
     *
     * \return the signature
     *
     * \throw std::invalid_argument the key type is not the key type of the algorithm
     * \throw CryptoError the backend failed
     */
    static std::vector<std::byte> sign(const PrivateKey<B>& key, std::string_view data);

    /*!
     * Verify a signature
     *
     * \param key the public key
     * \param data the data
     * \param signature the signature
     *
     * \return \c true when the signature is the signature of the data ( \c false when it is wrong or malformed)
     *
     * \throw std::invalid_argument the key type is not the key type of the algorithm
     * \throw CryptoError the backend failed
     */
    static bool verify(const PublicKey<B>& key, std::span<const std::byte> data, std::span<const std::byte> signature);

    /*!
     * Verify the signature of a text (without terminating null character)
     *
     * \param key the public key
     * \param data the text
     * \param signature the signature
     *
     * \return \c true when the signature is the signature of the text ( \c false when it is wrong or malformed)
     *
     * \throw std::invalid_argument the key type is not the key type of the algorithm
     * \throw CryptoError the backend failed
     */
    static bool verify(const PublicKey<B>& key, std::string_view data, std::span<const std::byte> signature);

  };

}  // anch::crypto

#include "crypto/impl/signature.hpp"

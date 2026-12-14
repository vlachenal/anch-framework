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

#include <stdexcept>

#include "crypto/bytes.hpp"

namespace anch::crypto {

  namespace detail {

    /*!
     * Check the type of a key
     *
     * \param actual the key type
     * \param expected the key type of the algorithm
     *
     * \throw std::invalid_argument different types
     */
    inline void
    checkKeyType(KeyType actual, KeyType expected) {
      if(actual != expected) {
	throw std::invalid_argument("Key type is not the key type of the signature algorithm");
      }
    }

  }  // anch::crypto::detail

  template<typename A, typename B>
  requires SignatureBackend<B, A>
  std::vector<std::byte>
  Signature<A, B>::sign(const PrivateKey<B>& key, std::span<const std::byte> data) {
    detail::checkKeyType(key.type(), A::keyType);
    return B::template Signature<A>::sign(key.backend(), data);
  }

  template<typename A, typename B>
  requires SignatureBackend<B, A>
  std::vector<std::byte>
  Signature<A, B>::sign(const PrivateKey<B>& key, std::string_view data) {
    return sign(key, anch::crypto::asBytes(data));
  }

  template<typename A, typename B>
  requires SignatureBackend<B, A>
  bool
  Signature<A, B>::verify(const PublicKey<B>& key, std::span<const std::byte> data, std::span<const std::byte> signature) {
    detail::checkKeyType(key.type(), A::keyType);
    return B::template Signature<A>::verify(key.backend(), data, signature);
  }

  template<typename A, typename B>
  requires SignatureBackend<B, A>
  bool
  Signature<A, B>::verify(const PublicKey<B>& key, std::string_view data, std::span<const std::byte> signature) {
    return verify(key, anch::crypto::asBytes(data), signature);
  }

}  // anch::crypto

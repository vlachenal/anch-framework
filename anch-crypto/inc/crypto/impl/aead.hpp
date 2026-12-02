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

#include <format>
#include <stdexcept>

#include "crypto/bytes.hpp"
#include "crypto/random.hpp"

namespace anch::crypto {

  template<typename A, typename B>
  requires AeadBackend<B, A> && RandomBackend<B>
  Aead<A, B>::Aead(const SecretKey& key): _impl(checkKey(key)) {
    // Nothing to do
  }

  template<typename A, typename B>
  requires AeadBackend<B, A> && RandomBackend<B>
  std::span<const std::byte>
  Aead<A, B>::checkKey(const SecretKey& key) {
    if(key.size() != A::keySize) {
      throw std::invalid_argument(std::format("AEAD key of {} bytes instead of {}", key.size(), A::keySize));
    }
    return key.bytes();
  }

  template<typename A, typename B>
  requires AeadBackend<B, A> && RandomBackend<B>
  std::vector<std::byte>
  Aead<A, B>::seal(std::span<const std::byte> plaintext, std::span<const std::byte> aad) {
    std::vector<std::byte> sealed(OVERHEAD + plaintext.size());
    std::span<std::byte> output(sealed);
    std::span<std::byte> nonce = output.first(A::nonceSize);
    anch::crypto::randomBytes<B>(nonce);
    _impl.seal(nonce, aad, plaintext, output.subspan(A::nonceSize, plaintext.size()), output.last(A::tagSize));
    return sealed;
  }

  template<typename A, typename B>
  requires AeadBackend<B, A> && RandomBackend<B>
  std::expected<std::vector<std::byte>, AeadError>
  Aead<A, B>::open(std::span<const std::byte> sealed, std::span<const std::byte> aad) {
    if(sealed.size() < OVERHEAD) {
      return std::unexpected(AeadError::TRUNCATED);
    }
    std::vector<std::byte> plaintext(sealed.size() - OVERHEAD);
    if(!_impl.open(sealed.first(A::nonceSize), aad, sealed.subspan(A::nonceSize, plaintext.size()),
		   sealed.last(A::tagSize), plaintext)) {
      anch::crypto::secureErase(plaintext); // Decrypted before authentication failure
      return std::unexpected(AeadError::AUTHENTICATION);
    }
    return plaintext;
  }

  template<typename A, typename B>
  requires AeadBackend<B, A> && RandomBackend<B>
  std::vector<std::byte>
  Aead<A, B>::sealWithNonce(const Nonce& nonce,
			    std::span<const std::byte> plaintext,
			    std::span<const std::byte> aad) {
    std::vector<std::byte> sealed(plaintext.size() + A::tagSize);
    std::span<std::byte> output(sealed);
    _impl.seal(nonce, aad, plaintext, output.first(plaintext.size()), output.last(A::tagSize));
    return sealed;
  }

  template<typename A, typename B>
  requires AeadBackend<B, A> && RandomBackend<B>
  std::expected<std::vector<std::byte>, AeadError>
  Aead<A, B>::openWithNonce(const Nonce& nonce,
			    std::span<const std::byte> sealed,
			    std::span<const std::byte> aad) {
    if(sealed.size() < A::tagSize) {
      return std::unexpected(AeadError::TRUNCATED);
    }
    std::vector<std::byte> plaintext(sealed.size() - A::tagSize);
    if(!_impl.open(nonce, aad, sealed.first(plaintext.size()), sealed.last(A::tagSize), plaintext)) {
      anch::crypto::secureErase(plaintext); // Decrypted before authentication failure
      return std::unexpected(AeadError::AUTHENTICATION);
    }
    return plaintext;
  }

}  // anch::crypto

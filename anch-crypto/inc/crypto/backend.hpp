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

#include <concepts>
#include <cstddef>
#include <span>

#include "crypto/algorithms.hpp"


namespace anch::crypto {

  /*!
   * \brief OpenSSL backend (header \c crypto/openssl.hpp , included by the API headers)
   *
   * Declared here as the default backend.
   *
   * \since 0.3
   */
  struct OpenSSL;

  /*!
   * \brief Default backend of \ref Digest , \ref Mac , \ref Aead , \ref Kdf and \ref randomBytes
   *
   * \since 0.3
   */
  using DefaultBackend = OpenSSL;

  /*!
   * \brief Backend which computes the digests of a hash function
   *
   * \c B::Digest<A> is default constructible (new digest), \c update adds data and \c finish writes the digest
   * ( \c A::size bytes) and starts a new digest.
   *
   * \since 0.3
   */
  template<typename B, typename A>
  concept DigestBackend = HashAlgorithm<A>
    && requires { typename B::template Digest<A>; }
    && std::default_initializable<typename B::template Digest<A>>
    && requires(typename B::template Digest<A>& impl, std::span<const std::byte> input, std::span<std::byte> output) {
      impl.update(input);
      impl.finish(output);
    };

  /*!
   * \brief Backend which computes the message authentication codes of an algorithm
   *
   * \c B::Mac<A> is constructed with the key bytes, \c update adds data and \c finish writes the code ( \c A::size
   * bytes) and starts a new code with the same key.
   *
   * \since 0.3
   */
  template<typename B, typename A>
  concept MacBackend = requires { { A::size } -> std::convertible_to<std::size_t>; }
    && requires { typename B::template Mac<A>; }
    && std::constructible_from<typename B::template Mac<A>, std::span<const std::byte>>
    && requires(typename B::template Mac<A>& impl, std::span<const std::byte> input, std::span<std::byte> output) {
      impl.update(input);
      impl.finish(output);
    };

  /*!
   * \brief Backend which encrypts and authenticates with an AEAD algorithm
   *
   * \c B::Aead<A> is constructed with the key bytes ( \c A::keySize ). \c seal(nonce,aad,plaintext,ciphertext,tag)
   * writes the ciphertext (plaintext size) and the tag ( \c A::tagSize ) ; \c open(nonce,aad,ciphertext,tag,plaintext)
   * writes the plaintext and returns \c false when authentication fails (the plaintext is then erased by the
   * caller).
   *
   * \since 0.3
   */
  template<typename B, typename A>
  concept AeadBackend = AeadAlgorithm<A>
    && requires { typename B::template Aead<A>; }
    && std::constructible_from<typename B::template Aead<A>, std::span<const std::byte>>
    && requires(typename B::template Aead<A>& impl, std::span<const std::byte> input, std::span<std::byte> output) {
      impl.seal(input, input, input, output, output);
      { impl.open(input, input, input, input, output) } -> std::same_as<bool>;
    };

  /*!
   * \brief Backend which derives keys with a key derivation function
   *
   * \c B::Kdf<A>::derive(key,salt,info,output) fills the output with derived bytes.
   *
   * \since 0.3
   */
  template<typename B, typename A>
  concept KdfBackend = requires { typename B::template Kdf<A>; }
    && requires(std::span<const std::byte> input, std::span<std::byte> output) {
      B::template Kdf<A>::derive(input, input, input, output);
    };

  /*!
   * \brief Backend which generates cryptographically secure random bytes ( \c B::random(output) )
   *
   * \since 0.3
   */
  template<typename B>
  concept RandomBackend = requires(std::span<std::byte> output) {
    B::random(output);
  };

}  // anch::crypto

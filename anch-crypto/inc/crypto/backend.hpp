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
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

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
   * \brief Default backend of \ref Digest , \ref Mac , \ref Aead , \ref KeyWrap , \ref Kdf , \ref randomBytes ,
   * \ref PublicKey , \ref PrivateKey and \ref Signature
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
   * \brief Backend which wraps keys with a key wrap algorithm
   *
   * \c B::KeyWrap<A> is constructed with the bytes of the wrapping key ( \c A::keySize ). \c wrap(key,wrapped) writes
   * the wrapped key ; \c unwrap(wrapped,key) writes the key at the beginning of a buffer of the size of the wrapped
   * key (larger than the key: backends can use all of it) and returns the size of the key, or nothing when the
   * integrity check fails. Sizes are checked by the caller, which erases the buffer.
   *
   * \since 0.6
   */
  template<typename B, typename A>
  concept KeyWrapBackend = KeyWrapAlgorithm<A>
    && requires { typename B::template KeyWrap<A>; }
    && std::constructible_from<typename B::template KeyWrap<A>, std::span<const std::byte>>
    && requires(typename B::template KeyWrap<A>& impl, std::span<const std::byte> input, std::span<std::byte> output) {
      impl.wrap(input, output);
      { impl.unwrap(input, output) } -> std::same_as<std::optional<std::size_t>>;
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

  /*!
   * \brief Backend which reads, writes and generates asymmetric keys
   *
   * \c B::PublicKey and \c B::PrivateKey are copyable (a copy shares the key). They are read from their PEM and DER
   * forms, public keys from their components (JWK) too, and private keys are generated. See \ref anch::crypto::PublicKey
   * and \ref anch::crypto::PrivateKey for the functions.
   *
   * \since 0.5
   */
  template<typename B>
  concept KeyBackend = requires { typename B::PublicKey; typename B::PrivateKey; }
    && std::copyable<typename B::PublicKey>
    && std::copyable<typename B::PrivateKey>
    && requires(const typename B::PublicKey& pub,
		const typename B::PrivateKey& priv,
		std::string_view text,
		std::span<const std::byte> bytes,
		KeyType type) {
      { B::PublicKey::fromPem(text) } -> std::same_as<typename B::PublicKey>;
      { B::PublicKey::fromDer(bytes) } -> std::same_as<typename B::PublicKey>;
      { B::PublicKey::fromRsa(bytes, bytes) } -> std::same_as<typename B::PublicKey>;
      { B::PublicKey::fromEc(type, bytes, bytes) } -> std::same_as<typename B::PublicKey>;
      { B::PublicKey::fromEd25519(bytes) } -> std::same_as<typename B::PublicKey>;
      { pub.type() } -> std::same_as<KeyType>;
      { pub.bits() } -> std::convertible_to<std::size_t>;
      { pub.toPem() } -> std::same_as<std::string>;
      { pub.toDer() } -> std::same_as<std::vector<std::byte>>;
      { pub.rsaModulus() } -> std::same_as<std::vector<std::byte>>;
      { pub.rsaExponent() } -> std::same_as<std::vector<std::byte>>;
      { pub.ecX() } -> std::same_as<std::vector<std::byte>>;
      { pub.ecY() } -> std::same_as<std::vector<std::byte>>;
      { pub.ed25519() } -> std::same_as<std::vector<std::byte>>;
      { B::PrivateKey::fromPem(text, text) } -> std::same_as<typename B::PrivateKey>;
      { B::PrivateKey::fromDer(bytes) } -> std::same_as<typename B::PrivateKey>;
      { B::PrivateKey::generate(type, std::size_t{}) } -> std::same_as<typename B::PrivateKey>;
      { priv.type() } -> std::same_as<KeyType>;
      { priv.bits() } -> std::convertible_to<std::size_t>;
      { priv.publicKey() } -> std::same_as<typename B::PublicKey>;
      { priv.toPem() } -> std::same_as<std::string>;
    };

  /*!
   * \brief Backend which signs and verifies with a signature algorithm
   *
   * \c B::Signature<A>::sign(key,data) returns the signature of the data with a private key of the type of the
   * algorithm ; \c B::Signature<A>::verify(key,data,signature) returns \c false when the signature is wrong or
   * malformed.
   *
   * \since 0.5
   */
  template<typename B, typename A>
  concept SignatureBackend = SignatureAlgorithm<A>
    && KeyBackend<B>
    && requires { typename B::template Signature<A>; }
    && requires(const typename B::PrivateKey& priv, const typename B::PublicKey& pub, std::span<const std::byte> bytes) {
      { B::template Signature<A>::sign(priv, bytes) } -> std::same_as<std::vector<std::byte>>;
      { B::template Signature<A>::verify(pub, bytes, bytes) } -> std::same_as<bool>;
    };

}  // anch::crypto

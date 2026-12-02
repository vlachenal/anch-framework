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

#include <array>
#include <cstddef>
#include <expected>
#include <span>
#include <vector>

#include "crypto/algorithms.hpp"
#include "crypto/backend.hpp"
#include "crypto/openssl.hpp"
#include "crypto/secretKey.hpp"


namespace anch::crypto {

  /*!
   * \brief Reason why a message is not opened
   *
   * \since 0.3
   */
  enum class AeadError {
    /*! The message is shorter than the nonce and the authentication tag */
    TRUNCATED,
    /*! Authentication failed: wrong key, modified message or associated data */
    AUTHENTICATION
  };

  /*!
   * \brief Authenticated encryption with associated data (AEAD)
   *
   * \ref seal encrypts and authenticates a message with a new random nonce: the sealed message is the nonce, the
   * ciphertext and the authentication tag. \ref open checks and decrypts it: a modified message is refused and no
   * plaintext is returned. Associated data (a header, an identifier, ...) are authenticated but neither encrypted
   * nor included in the sealed message: they are given again to open it.\n
   * \ref sealWithNonce and \ref openWithNonce are for protocols which give the nonce (a counter): a nonce must
   * never be used twice with the same key.\n
   * An object is not shared between threads.
   *
   * \tparam A the algorithm ( \ref Aes256Gcm , \ref ChaCha20Poly1305 , ...)
   * \tparam B the backend ( \ref OpenSSL by default)
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  template<typename A, typename B = DefaultBackend>
  requires AeadBackend<B, A> && RandomBackend<B>
  class Aead {

    // Attributes +
  public:
    /*! Nonce */
    using Nonce = std::array<std::byte, A::nonceSize>;

    /*! Size added to the plaintext by \ref seal (nonce and authentication tag) */
    static constexpr std::size_t OVERHEAD = A::nonceSize + A::tagSize;

  private:
    /*! Backend encryption */
    typename B::template Aead<A> _impl;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Aead constructor
     *
     * \param key the key ( \c A::keySize bytes ; the backend keeps its own copy: the key can be destroyed)
     *
     * \throw std::invalid_argument wrong key size
     * \throw CryptoError the backend failed
     */
    explicit Aead(const SecretKey& key);
    // Constructors -

    // Methods +
  public:
    /*!
     * Encrypt and authenticate a message with a random nonce
     *
     * \param plaintext the message
     * \param aad the associated data (authenticated, not encrypted)
     *
     * \return the sealed message: nonce, ciphertext and authentication tag
     */
    std::vector<std::byte> seal(std::span<const std::byte> plaintext, std::span<const std::byte> aad = {});

    /*!
     * Check and decrypt a message sealed by \ref seal
     *
     * \param sealed the sealed message
     * \param aad the associated data given to \ref seal
     *
     * \return the message, or the reason why it is refused
     */
    std::expected<std::vector<std::byte>, AeadError> open(std::span<const std::byte> sealed,
							  std::span<const std::byte> aad = {});

    /*!
     * Encrypt and authenticate a message with a nonce given by the protocol
     *
     * \param nonce the nonce (never used twice with the same key)
     * \param plaintext the message
     * \param aad the associated data (authenticated, not encrypted)
     *
     * \return the ciphertext and the authentication tag (without nonce)
     */
    std::vector<std::byte> sealWithNonce(const Nonce& nonce,
					 std::span<const std::byte> plaintext,
					 std::span<const std::byte> aad = {});

    /*!
     * Check and decrypt a message sealed by \ref sealWithNonce
     *
     * \param nonce the nonce
     * \param sealed the ciphertext and the authentication tag
     * \param aad the associated data
     *
     * \return the message, or the reason why it is refused
     */
    std::expected<std::vector<std::byte>, AeadError> openWithNonce(const Nonce& nonce,
								   std::span<const std::byte> sealed,
								   std::span<const std::byte> aad = {});

  private:
    /*!
     * Check the key size
     *
     * \param key the key
     *
     * \return the key bytes
     *
     * \throw std::invalid_argument wrong key size
     */
    static std::span<const std::byte> checkKey(const SecretKey& key);
    // Methods -

  };

}  // anch::crypto

#include "crypto/impl/aead.hpp"

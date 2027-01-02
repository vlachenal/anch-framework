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
#include <expected>
#include <span>
#include <vector>

#include "crypto/algorithms.hpp"
#include "crypto/backend.hpp"
#include "crypto/openssl.hpp"
#include "crypto/secretKey.hpp"


namespace anch::crypto {

  /*!
   * \brief Reason why a key is not unwrapped
   *
   * \since 0.6
   */
  enum class KeyWrapError {
    /*! The size can not be the one of a wrapped key */
    SIZE,
    /*! Integrity check failed: wrong wrapping key, modified value or other algorithm */
    INTEGRITY
  };

  /*!
   * \brief Key wrap: encryption of a key with another key, to store it or to send it
   *
   * \ref unwrap checks the wrapped key: a modified value is refused. Wrapping is deterministic: the same key gives the
   * same value. It is only for keys: use \ref Aead for messages.\n
   * The algorithms with padding ( \ref Aes256Kwp , ...) and without padding ( \ref Aes256Kw , ...) are not compatible,
   * even for the keys which both accept.\n
   * An object is not shared between threads.
   *
   * \tparam A the algorithm ( \ref Aes256Kw , \ref Aes256Kwp , ...)
   * \tparam B the backend ( \ref OpenSSL by default)
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  template<typename A, typename B = DefaultBackend>
  requires KeyWrapBackend<B, A>
  class KeyWrap {

    // Attributes +
  private:
    /*! Size added by the integrity check */
    static constexpr std::size_t BLOCK_SIZE = 8;

    /*! Backend key wrap */
    typename B::template KeyWrap<A> _impl;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref KeyWrap constructor
     *
     * \param wrappingKey the key which wraps the other ones ( \c A::keySize bytes ; the backend keeps its own copy: it
     *                    can be destroyed)
     *
     * \throw std::invalid_argument wrong key size
     * \throw CryptoError the backend failed
     */
    explicit KeyWrap(const SecretKey& wrappingKey);
    // Constructors -

    // Methods +
  public:
    /*!
     * Wrap a key
     *
     * \param key the key to wrap
     *
     * \return the wrapped key
     *
     * \throw std::invalid_argument the algorithm does not wrap keys of this size
     * \throw CryptoError the backend failed
     */
    std::vector<std::byte> wrap(const SecretKey& key);

    /*!
     * Check and unwrap a key wrapped by \ref wrap
     *
     * \param wrapped the wrapped key
     *
     * \return the key, or the reason why it is refused
     *
     * \throw CryptoError the backend failed
     */
    std::expected<SecretKey, KeyWrapError> unwrap(std::span<const std::byte> wrapped);

  private:
    /*!
     * Check the size of the wrapping key
     *
     * \param key the key
     *
     * \return the key bytes
     *
     * \throw std::invalid_argument wrong key size
     */
    static std::span<const std::byte> checkKey(const SecretKey& key);

    /*!
     * Check if the algorithm wraps the keys of a size
     *
     * \param size the size of the key to wrap
     *
     * \return \c true when it does, \c false otherwise
     */
    static constexpr bool accepts(std::size_t size) noexcept;
    // Methods -

  };

}  // anch::crypto

#include "crypto/impl/keyWrap.hpp"

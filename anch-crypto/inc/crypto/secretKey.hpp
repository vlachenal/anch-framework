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

#include <cstddef>
#include <memory>
#include <span>

#include "crypto/backend.hpp"
#include "crypto/random.hpp"


namespace anch::crypto {

  /*!
   * \brief Secret key bytes
   *
   * The bytes are allocated once and erased ( \ref secureErase ) when the key is destroyed or assigned. A key is not
   * copyable (moving it does not copy its bytes) and is never written to a stream: it can be read with \ref bytes ,
   * to be stored or sent by the application.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_CRYPTO_EXPORT SecretKey {

    // Attributes +
  private:
    /*! Key bytes */
    std::unique_ptr<std::byte[]> _bytes;

    /*! Key size */
    std::size_t _size;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref SecretKey constructor: copy of key bytes (the source is not erased)
     *
     * \param bytes the key bytes
     */
    explicit SecretKey(std::span<const std::byte> bytes);

    /*!
     * \ref SecretKey constructor: key of zeros, to fill with \ref bytes
     *
     * \param size the key size
     */
    explicit SecretKey(std::size_t size);

    /*!
     * \ref SecretKey move constructor: the moved key is empty
     *
     * \param other the key to move
     */
    SecretKey(SecretKey&& other) noexcept;

    /*! Keys are not copyable */
    SecretKey(const SecretKey&) = delete;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref SecretKey destructor: the key bytes are erased
     */
    ~SecretKey() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Generate a random key
     *
     * \tparam B the backend which generates random bytes
     *
     * \param size the key size
     *
     * \return the key
     *
     * \throw CryptoError the generator failed
     */
    template<typename B = DefaultBackend>
    requires RandomBackend<B>
    static SecretKey generate(std::size_t size);

    /*!
     * Move assignment: the current bytes are erased, the moved key is empty
     *
     * \param other the key to move
     *
     * \return \c this
     */
    SecretKey& operator=(SecretKey&& other) noexcept;

    /*! Keys are not copyable */
    SecretKey& operator=(const SecretKey&) = delete;

    /*!
     * Key bytes getter
     *
     * \return the key bytes
     */
    std::span<const std::byte> bytes() const noexcept;

    /*!
     * Key bytes getter, to fill the key
     *
     * \return the key bytes
     */
    std::span<std::byte> bytes() noexcept;

    /*!
     * Key size getter
     *
     * \return the key size in bytes (0 for a moved key)
     */
    std::size_t size() const noexcept;

    /*!
     * Compare keys in constant time ( \ref constantTimeEquals )
     *
     * \param other the key to compare
     *
     * \return \c true when keys have the same bytes
     */
    bool operator==(const SecretKey& other) const noexcept;
    // Methods -

  };

}  // anch::crypto

#include "crypto/impl/secretKey.hpp"

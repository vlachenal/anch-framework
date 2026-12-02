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
#include <span>
#include <string_view>

#include "crypto/algorithms.hpp"
#include "crypto/backend.hpp"
#include "crypto/openssl.hpp"
#include "crypto/secretKey.hpp"


namespace anch::crypto {

  /*!
   * \brief Message authentication code
   *
   * The key is given once: data are added with \ref update ; \ref finish returns the code (and \ref verify checks it
   * in constant time), then a new code starts with the same key. An object is not shared between threads.
   *
   * \tparam A the algorithm ( \ref Hmac )
   * \tparam B the backend ( \ref OpenSSL by default)
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  template<typename A, typename B = DefaultBackend>
  requires MacBackend<B, A>
  class Mac {

    // Attributes +
  public:
    /*! Authentication code */
    using Output = std::array<std::byte, A::size>;

  private:
    /*! Backend authentication code */
    typename B::template Mac<A> _impl;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Mac constructor
     *
     * \param key the key (the backend keeps its own copy: the key can be destroyed)
     *
     * \throw CryptoError the backend failed
     */
    explicit Mac(const SecretKey& key);
    // Constructors -

    // Methods +
  public:
    /*!
     * Authentication code of data
     *
     * \param key the key
     * \param data the data
     *
     * \return the authentication code
     */
    static Output of(const SecretKey& key, std::span<const std::byte> data);

    /*!
     * Authentication code of a text (without terminating null character)
     *
     * \param key the key
     * \param data the text
     *
     * \return the authentication code
     */
    static Output of(const SecretKey& key, std::string_view data);

    /*!
     * Add data
     *
     * \param data the data
     *
     * \return \c this
     */
    Mac& update(std::span<const std::byte> data);

    /*!
     * Add a text (without terminating null character)
     *
     * \param data the text
     *
     * \return \c this
     */
    Mac& update(std::string_view data);

    /*!
     * Compute the authentication code of the added data, and start a new code with the same key
     *
     * \return the authentication code
     */
    Output finish();

    /*!
     * Compare the authentication code of the added data with an expected one, in constant time, and start a new
     * code with the same key
     *
     * \param expected the expected authentication code (received with the data)
     *
     * \return \c true when codes are the same
     */
    bool verify(std::span<const std::byte> expected);
    // Methods -

  };

}  // anch::crypto

#include "crypto/impl/mac.hpp"

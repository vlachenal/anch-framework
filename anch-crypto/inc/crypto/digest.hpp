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
#include <istream>
#include <span>
#include <string_view>

#include "crypto/algorithms.hpp"
#include "crypto/backend.hpp"
#include "crypto/openssl.hpp"


namespace anch::crypto {

  /*!
   * \brief Digest of a hash function
   *
   * Data are added with \ref update ; \ref finish returns the digest and starts a new one, so that an object can
   * compute several digests. An object is not shared between threads.
   *
   * \tparam A the hash function ( \ref Sha256 , \ref Sha3_256 , ...)
   * \tparam B the backend ( \ref OpenSSL by default)
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  template<typename A, typename B = DefaultBackend>
  requires DigestBackend<B, A>
  class Digest {

    // Attributes +
  public:
    /*! Digest */
    using Output = std::array<std::byte, A::size>;

  private:
    /*! Backend digest */
    typename B::template Digest<A> _impl;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Digest constructor
     *
     * \throw CryptoError the backend failed
     */
    Digest() = default;
    // Constructors -

    // Methods +
  public:
    /*!
     * Digest of data
     *
     * \param data the data
     *
     * \return the digest
     */
    static Output of(std::span<const std::byte> data);

    /*!
     * Digest of a text (without terminating null character)
     *
     * \param data the text
     *
     * \return the digest
     */
    static Output of(std::string_view data);

    /*!
     * Add data
     *
     * \param data the data
     *
     * \return \c this
     */
    Digest& update(std::span<const std::byte> data);

    /*!
     * Add a text (without terminating null character)
     *
     * \param data the text
     *
     * \return \c this
     */
    Digest& update(std::string_view data);

    /*!
     * Add the content of a stream, until its end
     *
     * \param input the stream
     *
     * \return \c this
     */
    Digest& update(std::istream& input);

    /*!
     * Compute the digest of the added data, and start a new digest
     *
     * \return the digest
     */
    Output finish();
    // Methods -

  };

}  // anch::crypto

#include "crypto/impl/digest.hpp"

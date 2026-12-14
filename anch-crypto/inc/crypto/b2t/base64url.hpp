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

#include "anch-crypto-export.hpp"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anch::crypto {

  /*!
   * \brief Base64url encoding without padding (RFC 4648 section 5, RFC 7515 section 2)
   *
   * Encoding of JSON Web Tokens, JWK components, PKCE challenges, ... Decoding is strict: only the canonical text of
   * some bytes is accepted (characters of the URL alphabet only, no padding, unused bits of the last character set
   * to 0), so that a value has one encoding. \ref Base64 decodes leniently with \c URL and \c NOPADDING options.
   * \snippet{trimleft} anch-crypto/examples/base64.cpp base64url
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_CRYPTO_EXPORT Base64Url {

    // Constructors +
  private:
    /*!
     * \ref Base64Url private constructor: static functions only
     */
    Base64Url() = delete;
    // Constructors -

    // Methods +
  public:
    /*!
     * Encode bytes
     *
     * \param data the bytes
     *
     * \return the base64url text
     */
    static std::string encode(std::span<const std::byte> data);

    /*!
     * Encode a text (without terminating null character)
     *
     * \param data the text
     *
     * \return the base64url text
     */
    static std::string encode(std::string_view data);

    /*!
     * Decode a base64url text
     *
     * \param text the base64url text
     *
     * \return the bytes
     *
     * \throw std::invalid_argument not the canonical base64url text of some bytes
     */
    static std::vector<std::byte> decode(std::string_view text);

    /*!
     * Decode a base64url text into a text
     *
     * \param text the base64url text
     *
     * \return the decoded text
     *
     * \throw std::invalid_argument not the canonical base64url text of some bytes
     */
    static std::string decodeText(std::string_view text);
    // Methods -

  };

}  // anch::crypto

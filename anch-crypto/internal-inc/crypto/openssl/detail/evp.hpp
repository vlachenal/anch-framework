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

#include <cstddef>
#include <span>
#include <string_view>


// Helpers of the OpenSSL backend sources (internal header, never installed)
namespace anch::crypto::openssl::detail {

  /*!
   * Throw a \ref anch::crypto::CryptoError with the first error of the OpenSSL error queue (which is cleared)
   *
   * \param what the failed operation
   */
  [[noreturn]] void fail(std::string_view what);

  /*!
   * Check the result of an OpenSSL function (1 on success)
   *
   * \param result the result
   * \param what the operation
   */
  inline void
  check(int result, std::string_view what) {
    if(result != 1) {
      fail(what);
    }
  }

  /*!
   * OpenSSL bytes of a span
   *
   * \param bytes the bytes
   *
   * \return the OpenSSL bytes
   */
  inline const unsigned char*
  uchars(std::span<const std::byte> bytes) {
    return reinterpret_cast<const unsigned char*>(bytes.data());
  }

  /*!
   * OpenSSL bytes of a span
   *
   * \param bytes the bytes
   *
   * \return the OpenSSL bytes
   */
  inline unsigned char*
  uchars(std::span<std::byte> bytes) {
    return reinterpret_cast<unsigned char*>(bytes.data());
  }

}  // anch::crypto::openssl::detail

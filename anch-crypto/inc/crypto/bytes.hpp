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
#include <span>
#include <string>
#include <string_view>


namespace anch::crypto {

  /*!
   * Bytes of a text (without terminating null character)
   *
   * \param text the text
   *
   * \return the bytes of the text (valid as long as the text)
   *
   * \since 0.3
   */
  inline std::span<const std::byte> asBytes(std::string_view text) noexcept;

  /*!
   * Lowercase hexadecimal text of bytes
   *
   * \param bytes the bytes
   *
   * \return the hexadecimal text (two characters per byte)
   *
   * \since 0.3
   */
  ANCH_CRYPTO_EXPORT std::string toHex(std::span<const std::byte> bytes);

  /*!
   * Compare bytes in a time which only depends on their size: comparison of authentication codes, which must not
   * reveal the position of the first different byte.
   *
   * \param left the first bytes
   * \param right the second bytes
   *
   * \return \c true when they have the same size and the same bytes
   *
   * \since 0.3
   */
  ANCH_CRYPTO_EXPORT bool constantTimeEquals(std::span<const std::byte> left, std::span<const std::byte> right) noexcept;

  /*!
   * Erase bytes: the compiler does not remove the writes, even if the memory is not read anymore
   *
   * \param bytes the bytes to erase (set to 0)
   *
   * \since 0.3
   */
  ANCH_CRYPTO_EXPORT void secureErase(std::span<std::byte> bytes) noexcept;

}  // anch::crypto

#include "crypto/impl/bytes.hpp"

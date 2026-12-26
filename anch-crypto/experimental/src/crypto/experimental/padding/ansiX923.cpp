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
#include "crypto/experimental/padding/ansiX923.hpp"

#include <algorithm>

using anch::crypto::experimental::ANSIX923;


/*!
 * Pad data
 *
 * \param data the data to pad
 * \param len the data length: 0 for a whole block of padding
 * \param expLen the expected length
 */
void
ANSIX923::pad(uint8_t* data, std::size_t len, std::size_t expLen) {
  if(len < expLen) {
    std::fill(data + len, data + expLen - 1, static_cast<uint8_t>(0x00));
    data[expLen - 1] = static_cast<uint8_t>(expLen - len);
  }
}

/*!
 * Unpad data
 *
 * \param data the data to unpad
 * \param len the block length
 *
 * \return the data length, \c len when the padding is not valid
 */
std::size_t
ANSIX923::length(uint8_t* data, std::size_t len) {
  const uint8_t nbBytes = data[len - 1];
  if(nbBytes == 0 || nbBytes > len) {
    return len;
  }
  const std::size_t dataLen = len - nbBytes;
  const bool isPadded = std::all_of(data + dataLen, data + len - 1, [](uint8_t byte) { return byte == 0x00; });
  return isPadded ? dataLen : len;
}

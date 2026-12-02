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
#include "crypto/bytes.hpp"

#include <cstring>
#include <string.h>


std::string
anch::crypto::toHex(std::span<const std::byte> bytes) {
  static constexpr char DIGITS[] = "0123456789abcdef";
  std::string hex;
  hex.reserve(bytes.size() * 2);
  for(std::byte byte : bytes) {
    hex.push_back(DIGITS[std::to_integer<unsigned int>(byte) >> 4]);
    hex.push_back(DIGITS[std::to_integer<unsigned int>(byte) & 0x0f]);
  }
  return hex;
}

bool
anch::crypto::constantTimeEquals(std::span<const std::byte> left, std::span<const std::byte> right) noexcept {
  if(left.size() != right.size()) { // Sizes are public
    return false;
  }
  // Every byte is read: the accumulated difference is volatile so that the loop does not stop at the first difference
  volatile std::byte diff{0};
  for(std::size_t i = 0 ; i < left.size() ; ++i) {
    diff = diff | (left[i] ^ right[i]);
  }
  return diff == std::byte{0};
}

void
anch::crypto::secureErase(std::span<std::byte> bytes) noexcept {
  if(bytes.empty()) {
    return;
  }
#if defined(__GLIBC__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
  ::explicit_bzero(bytes.data(), bytes.size());
#else
  volatile std::byte* data = bytes.data();
  for(std::size_t i = 0 ; i < bytes.size() ; ++i) {
    data[i] = std::byte{0};
  }
#endif
}

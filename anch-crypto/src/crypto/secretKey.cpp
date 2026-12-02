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
#include "crypto/secretKey.hpp"
#include "crypto/bytes.hpp"

#include <algorithm>
#include <utility>

using anch::crypto::SecretKey;


SecretKey::SecretKey(std::span<const std::byte> bytes):
  _bytes(std::make_unique<std::byte[]>(bytes.size())),
  _size(bytes.size()) {
  std::ranges::copy(bytes, _bytes.get());
}

SecretKey::SecretKey(std::size_t size):
  _bytes(std::make_unique<std::byte[]>(size)),
  _size(size) {
  // Nothing to do: bytes are initialized to 0
}

SecretKey::SecretKey(SecretKey&& other) noexcept:
  _bytes(std::move(other._bytes)),
  _size(std::exchange(other._size, 0)) {
  // Nothing to do
}

SecretKey::~SecretKey() noexcept {
  anch::crypto::secureErase(bytes());
}

SecretKey&
SecretKey::operator=(SecretKey&& other) noexcept {
  if(this != &other) {
    anch::crypto::secureErase(bytes());
    _bytes = std::move(other._bytes);
    _size = std::exchange(other._size, 0);
  }
  return *this;
}

std::span<const std::byte>
SecretKey::bytes() const noexcept {
  return {_bytes.get(), _size};
}

std::span<std::byte>
SecretKey::bytes() noexcept {
  return {_bytes.get(), _size};
}

std::size_t
SecretKey::size() const noexcept {
  return _size;
}

bool
SecretKey::operator==(const SecretKey& other) const noexcept {
  return anch::crypto::constantTimeEquals(bytes(), other.bytes());
}

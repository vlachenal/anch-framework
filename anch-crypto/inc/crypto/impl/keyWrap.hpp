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

#include <format>
#include <optional>
#include <stdexcept>
#include <utility>

namespace anch::crypto {

  template<typename A, typename B>
  requires KeyWrapBackend<B, A>
  KeyWrap<A, B>::KeyWrap(const SecretKey& wrappingKey): _impl(checkKey(wrappingKey)) {
    // Nothing to do
  }

  template<typename A, typename B>
  requires KeyWrapBackend<B, A>
  std::span<const std::byte>
  KeyWrap<A, B>::checkKey(const SecretKey& key) {
    if(key.size() != A::keySize) {
      throw std::invalid_argument(std::format("Wrapping key of {} bytes instead of {}", key.size(), A::keySize));
    }
    return key.bytes();
  }

  template<typename A, typename B>
  requires KeyWrapBackend<B, A>
  constexpr bool
  KeyWrap<A, B>::accepts(std::size_t size) noexcept {
    if constexpr(A::padded) {
      return size > 0;
    } else {
      return size >= 2 * BLOCK_SIZE && size % BLOCK_SIZE == 0;
    }
  }

  template<typename A, typename B>
  requires KeyWrapBackend<B, A>
  std::vector<std::byte>
  KeyWrap<A, B>::wrap(const SecretKey& key) {
    if(!accepts(key.size())) {
      throw std::invalid_argument(std::format("Key of {} bytes can not be wrapped {} padding", key.size(),
					      A::padded ? "with" : "without"));
    }
    std::vector<std::byte> wrapped((key.size() + BLOCK_SIZE - 1) / BLOCK_SIZE * BLOCK_SIZE + BLOCK_SIZE);
    _impl.wrap(key.bytes(), wrapped);
    return wrapped;
  }

  template<typename A, typename B>
  requires KeyWrapBackend<B, A>
  std::expected<SecretKey, KeyWrapError>
  KeyWrap<A, B>::unwrap(std::span<const std::byte> wrapped) {
    if(wrapped.size() % BLOCK_SIZE != 0 || wrapped.size() < BLOCK_SIZE || !accepts(wrapped.size() - BLOCK_SIZE)) {
      return std::unexpected(KeyWrapError::SIZE);
    }
    SecretKey buffer(wrapped.size()); // Larger than the key (see KeyWrapBackend), erased by its destructor
    const std::optional<std::size_t> size = _impl.unwrap(wrapped, buffer.bytes());
    if(!size.has_value()) {
      return std::unexpected(KeyWrapError::INTEGRITY);
    }
    return SecretKey(std::as_const(buffer).bytes().first(*size));
  }

}  // anch::crypto

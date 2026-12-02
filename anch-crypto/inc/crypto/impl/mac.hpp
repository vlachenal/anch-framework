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

#include "crypto/bytes.hpp"

namespace anch::crypto {

  template<typename A, typename B>
  requires MacBackend<B, A>
  Mac<A, B>::Mac(const SecretKey& key): _impl(key.bytes()) {
    // Nothing to do
  }

  template<typename A, typename B>
  requires MacBackend<B, A>
  typename Mac<A, B>::Output
  Mac<A, B>::of(const SecretKey& key, std::span<const std::byte> data) {
    Mac<A, B> mac(key);
    mac.update(data);
    return mac.finish();
  }

  template<typename A, typename B>
  requires MacBackend<B, A>
  typename Mac<A, B>::Output
  Mac<A, B>::of(const SecretKey& key, std::string_view data) {
    return of(key, anch::crypto::asBytes(data));
  }

  template<typename A, typename B>
  requires MacBackend<B, A>
  Mac<A, B>&
  Mac<A, B>::update(std::span<const std::byte> data) {
    _impl.update(data);
    return *this;
  }

  template<typename A, typename B>
  requires MacBackend<B, A>
  Mac<A, B>&
  Mac<A, B>::update(std::string_view data) {
    return update(anch::crypto::asBytes(data));
  }

  template<typename A, typename B>
  requires MacBackend<B, A>
  typename Mac<A, B>::Output
  Mac<A, B>::finish() {
    Output output;
    _impl.finish(output);
    return output;
  }

  template<typename A, typename B>
  requires MacBackend<B, A>
  bool
  Mac<A, B>::verify(std::span<const std::byte> expected) {
    Output actual = finish();
    return anch::crypto::constantTimeEquals(actual, expected);
  }

}  // anch::crypto

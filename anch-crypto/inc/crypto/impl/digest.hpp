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
  requires DigestBackend<B, A>
  typename Digest<A, B>::Output
  Digest<A, B>::of(std::span<const std::byte> data) {
    Digest<A, B> digest;
    digest.update(data);
    return digest.finish();
  }

  template<typename A, typename B>
  requires DigestBackend<B, A>
  typename Digest<A, B>::Output
  Digest<A, B>::of(std::string_view data) {
    return of(anch::crypto::asBytes(data));
  }

  template<typename A, typename B>
  requires DigestBackend<B, A>
  Digest<A, B>&
  Digest<A, B>::update(std::span<const std::byte> data) {
    _impl.update(data);
    return *this;
  }

  template<typename A, typename B>
  requires DigestBackend<B, A>
  Digest<A, B>&
  Digest<A, B>::update(std::string_view data) {
    return update(anch::crypto::asBytes(data));
  }

  template<typename A, typename B>
  requires DigestBackend<B, A>
  Digest<A, B>&
  Digest<A, B>::update(std::istream& input) {
    std::array<char, 8192> buffer;
    while(input.read(buffer.data(), buffer.size()) || input.gcount() > 0) {
      update(std::as_bytes(std::span(buffer.data(), static_cast<std::size_t>(input.gcount()))));
    }
    return *this;
  }

  template<typename A, typename B>
  requires DigestBackend<B, A>
  typename Digest<A, B>::Output
  Digest<A, B>::finish() {
    Output output;
    _impl.finish(output);
    return output;
  }

}  // anch::crypto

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

namespace anch::crypto {

  template<typename A, typename B>
  requires KdfBackend<B, A>
  SecretKey
  Kdf<A, B>::derive(const SecretKey& secret,
		    std::size_t size,
		    std::span<const std::byte> salt,
		    std::span<const std::byte> info) {
    SecretKey key(size);
    B::template Kdf<A>::derive(secret.bytes(), salt, info, key.bytes());
    return key;
  }

}  // anch::crypto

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
#include "crypto/uuid.hpp"

#include "crypto/digest.hpp"
#include "uuid.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

using anch::UUID;


namespace {

  /*!
   * Generate name based UUID according to RFC 9562: the first 16 bytes of the digest are used (big-endian), version
   * and variant bits are forced.
   *
   * \tparam A the hash algorithm
   * \tparam V the UUID version
   *
   * \param data the data to hash (namespace UUID bytes followed by name, see \c anch::UUID::generateUUID )
   *
   * \return the UUID
   */
  template<typename A, uint8_t V>
  UUID
  generateUUID(const std::string& data) {
    const auto digest = anch::crypto::Digest<A>::of(data);
    std::array<uint8_t,16> bytes;
    std::ranges::transform(digest.begin(), digest.begin() + 16, bytes.begin(),
			   [](std::byte b) { return std::to_integer<uint8_t>(b); });
    bytes[6] = static_cast<uint8_t>((bytes[6] & 0x0F) | (V << 4));
    bytes[8] = static_cast<uint8_t>((bytes[8] & 0x3F) | 0x80); // RFC 9562 variant (10xx)
    return UUID::fromBytes(bytes);
  }

}

void
anch::crypto::registerMD5UUIDProvider() {
  UUID::registerProvider(UUID::Version::MD5_HASH, &generateUUID<anch::crypto::Md5, 3>);
}

void
anch::crypto::registerSHA1UUIDProvider() {
  UUID::registerProvider(UUID::Version::SHA1_HASH, &generateUUID<anch::crypto::Sha1, 5>);
}

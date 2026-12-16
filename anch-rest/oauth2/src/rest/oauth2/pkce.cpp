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
#include "rest/oauth2/pkce.hpp"

#include <array>
#include <cstddef>

#include "crypto/algorithms.hpp"
#include "crypto/b2t/base64url.hpp"
#include "crypto/digest.hpp"
#include "crypto/random.hpp"

std::string
anch::rest::oauth2::randomText() {
  std::array<std::byte, 32> bytes;
  anch::crypto::randomBytes(bytes);
  return anch::crypto::Base64Url::encode(bytes);
}

std::string
anch::rest::oauth2::codeChallenge(std::string_view verifier) {
  return anch::crypto::Base64Url::encode(anch::crypto::Digest<anch::crypto::Sha256>::of(verifier));
}

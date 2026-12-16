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
#include "rest/oidc/stateStore.hpp"

#include <cstddef>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

#include "crypto/aead.hpp"
#include "crypto/algorithms.hpp"
#include "crypto/b2t/base64url.hpp"
#include "crypto/bytes.hpp"
#include "json/json.hpp"

using anch::rest::oidc::LoginState;
using anch::rest::oidc::LoginStateStore;
using anch::rest::oidc::SealedStateStore;

namespace {

  /*! Encryption: an object is not shared between threads, it is made for each call */
  using Cipher = anch::crypto::Aead<anch::crypto::Aes256Gcm>;

  /*! Associated data: what is encrypted for another use with the same key is not a login */
  constexpr std::string_view PURPOSE = "anch-rest-oidc login 1";

}

// Login state store +
LoginStateStore::~LoginStateStore() {
  // Nothing to do
}
// Login state store -

// Sealed state store +
SealedStateStore::SealedStateStore(anch::crypto::SecretKey key):
  _key(std::move(key)) {
  if(_key.size() != anch::crypto::Aes256Gcm::keySize) {
    throw std::invalid_argument("Login state key: 32 bytes are expected");
  }
}

SealedStateStore::~SealedStateStore() {
  // Nothing to do
}

std::string
SealedStateStore::save(const LoginState& login) const {
  const std::string json = anch::json::serialize(login, anch::json::DEFAULT_MAPPING_OPTIONS);
  return anch::crypto::Base64Url::encode(Cipher(_key).seal(anch::crypto::asBytes(json), anch::crypto::asBytes(PURPOSE)));
}

std::optional<LoginState>
SealedStateStore::take(std::string_view value) const {
  std::vector<std::byte> sealed;
  try {
    sealed = anch::crypto::Base64Url::decode(value);
  } catch(const std::invalid_argument&) {
    return std::nullopt;
  }
  const auto json = Cipher(_key).open(sealed, anch::crypto::asBytes(PURPOSE));
  if(!json) {
    return std::nullopt;
  }
  std::istringstream input(std::string(reinterpret_cast<const char*>(json->data()), json->size()));
  try {
    return anch::json::deserialize<LoginState>(input, anch::json::DEFAULT_MAPPING_OPTIONS);
  } catch(const anch::json::MappingError&) { // login of another version of the application
    return std::nullopt;
  }
}
// Sealed state store -

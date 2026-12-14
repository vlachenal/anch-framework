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
#include "jwt/signer.hpp"
#include "crypto/b2t/base64url.hpp"

#include <stdexcept>
#include <utility>

using anch::jwt::Claims;
using anch::jwt::Header;
using anch::jwt::Signer;
using anch::jwt::SigningKey;


Signer::Signer(SigningKey key): _key(std::move(key)) {
  // Nothing to do
}

std::string
Signer::signJson(const Claims& claims, std::string_view custom) const {
  if(custom.size() < 2 || custom.front() != '{' || custom.back() != '}') {
    throw std::invalid_argument("Custom claims are not a JSON object");
  }
  Header header;
  header.algorithm = std::string(anch::jwt::name(_key.getAlgorithm()));
  header.type = "JWT";
  header.keyId = _key.getId();
  const std::string registered = anch::json::serialize(claims, anch::jwt::detail::claimsOptions());
  // One JSON object: registered claims then custom claims
  std::string payload;
  if(custom == "{}") {
    payload = registered;
  } else if(registered == "{}") {
    payload = custom;
  } else {
    payload = registered.substr(0, registered.size() - 1) + ',' + std::string(custom.substr(1));
  }
  std::string token = anch::crypto::Base64Url::encode(anch::json::serialize(header, anch::jwt::detail::claimsOptions()));
  token += '.';
  token += anch::crypto::Base64Url::encode(payload);
  const std::vector<std::byte> signature = _key.sign(token);
  token += '.';
  token += anch::crypto::Base64Url::encode(signature);
  return token;
}

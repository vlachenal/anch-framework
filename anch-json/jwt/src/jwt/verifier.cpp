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
#include "jwt/verifier.hpp"
#include "crypto/b2t/base64url.hpp"

#include <algorithm>
#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <utility>

using anch::jwt::Algorithm;
using anch::jwt::Claims;
using anch::jwt::Header;
using anch::jwt::JwtError;
using anch::jwt::Reason;
using anch::jwt::VerificationKey;
using anch::jwt::Verified;
using anch::jwt::Verifier;
using anch::jwt::VerifierOptions;


namespace {

  /*!
   * Read a JSON object of the token
   *
   * \tparam T the object type
   *
   * \param json the JSON text
   * \param reason the reason of the error
   * \param what the read object
   *
   * \return the object
   */
  template<typename T>
  T
  read(const std::string& json, Reason reason, const char* what) {
    std::istringstream input(json);
    try {
      return anch::json::deserialize<T>(input, anch::jwt::detail::claimsOptions());
    } catch(const anch::json::MappingError& error) {
      throw JwtError(reason, std::string("Invalid ") + what + ": " + error.what());
    }
  }

  /*!
   * Decode a base64url part of the token
   *
   * \param part the part
   * \param what the part name
   *
   * \return the decoded part
   */
  std::string
  decode(std::string_view part, const char* what) {
    try {
      return anch::crypto::Base64Url::decodeText(part);
    } catch(const std::invalid_argument&) {
      throw JwtError(Reason::MALFORMED, std::string("Invalid base64url ") + what);
    }
  }

  /*!
   * Check the dates and the audience and issuer of the claims
   *
   * \param claims the claims
   * \param options the checks
   */
  void
  checkClaims(const Claims& claims, const VerifierOptions& options) {
    const auto clock = options.clock ? options.clock() : std::chrono::system_clock::now();
    const std::int64_t now = std::chrono::duration_cast<std::chrono::seconds>(clock.time_since_epoch()).count();
    const std::int64_t leeway = options.leeway.count();
    if(claims.expiration) {
      // Token is valid before its expiration time (comparisons written to never overflow)
      if(now - leeway >= *claims.expiration) {
	throw JwtError(Reason::EXPIRED, "Expired token");
      }
    } else if(options.requireExpiration) {
      throw JwtError(Reason::EXPIRED, "Token has no expiration time");
    }
    if(claims.notBefore && now + leeway < *claims.notBefore) {
      throw JwtError(Reason::NOT_YET_VALID, "Token is not valid yet");
    }
    if(options.issuer && claims.issuer != options.issuer) {
      throw JwtError(Reason::ISSUER, "Unexpected issuer");
    }
    if(!options.audiences.empty()) {
      const bool expected = claims.audience && std::ranges::any_of(claims.audience->values, [&](const std::string& aud) {
	return std::ranges::find(options.audiences, aud) != options.audiences.end();
      });
      if(!expected) {
	throw JwtError(Reason::AUDIENCE, "Unexpected audience");
      }
    }
  }

}


Verifier::Verifier(std::vector<VerificationKey> keys, VerifierOptions options):
  Verifier(std::make_shared<const anch::jwt::StaticKeySet>(std::move(keys)), std::move(options)) {
  // Nothing to do
}

Verifier::Verifier(std::shared_ptr<const anch::jwt::KeySet> keys, VerifierOptions options):
  _keys(std::move(keys)),
  _options(std::move(options)) {
  if(!_keys) {
    throw std::invalid_argument("JWT verifier without key set");
  }
}

Verified
Verifier::check(std::string_view token) const {
  if(token.size() > _options.maxSize) {
    throw JwtError(Reason::MALFORMED, "Token is too large");
  }
  const std::size_t first = token.find('.');
  const std::size_t second = (first == std::string_view::npos) ? first : token.find('.', first + 1);
  if(second == std::string_view::npos || token.find('.', second + 1) != std::string_view::npos) {
    throw JwtError(Reason::MALFORMED, "Token is not a JWS compact serialization");
  }

  // Header and algorithm
  Header header = read<Header>(decode(token.substr(0, first), "header"), Reason::MALFORMED, "header");
  if(!header.critical.empty()) {
    throw JwtError(Reason::MALFORMED, "Critical header parameters are not supported");
  }
  std::optional<Algorithm> algorithm = anch::jwt::algorithmOf(header.algorithm);
  if(!algorithm) {
    throw JwtError(Reason::ALGORITHM, "Unsupported algorithm");
  }

  // Keys: the key named by the token, keys of its algorithm
  std::vector<const VerificationKey*> candidates;
  bool named = false;
  const std::shared_ptr<const std::vector<VerificationKey>> keys = _keys->keys(header.keyId);
  for(const VerificationKey& key : *keys) {
    if(header.keyId && key.getId() != header.keyId) {
      continue;
    }
    named = true;
    if(key.getAlgorithm() == *algorithm) {
      candidates.push_back(&key);
    }
  }
  if(!named) {
    throw JwtError(Reason::KEY, "Unknown key");
  }
  if(candidates.empty()) {
    throw JwtError(Reason::ALGORITHM, "Algorithm is not the algorithm of the keys");
  }

  // Signature of header.payload, then payload
  std::vector<std::byte> signature;
  try {
    signature = anch::crypto::Base64Url::decode(token.substr(second + 1));
  } catch(const std::invalid_argument&) {
    throw JwtError(Reason::MALFORMED, "Invalid base64url signature");
  }
  const std::string_view data = token.substr(0, second);
  const bool valid = std::ranges::any_of(candidates, [&](const VerificationKey* key) {
    return key->verify(data, signature);
  });
  if(!valid) {
    throw JwtError(Reason::SIGNATURE, "Invalid signature");
  }
  std::string payload = decode(token.substr(first + 1, second - first - 1), "payload");
  Claims claims = read<Claims>(payload, Reason::CLAIMS, "claims");
  checkClaims(claims, _options);
  return Verified{std::move(header), std::move(claims), std::move(payload)};
}

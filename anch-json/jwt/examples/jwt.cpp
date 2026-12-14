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
#include "jwt/jwk.hpp"
#include "jwt/keySet.hpp"
#include "jwt/signer.hpp"
#include "jwt/verifier.hpp"

#include <chrono>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "crypto/keys.hpp"

//! [claims]
// Custom claims: described once, like any other object
struct Profile {
  std::string name;
  std::vector<std::string> roles;
};

template<>
struct anch::Mapping<Profile> {
  static void
  registerObject(anch::ObjectMapper<Profile> auto& mapper) {
    mapper
      .registerField("name", &Profile::name)
      .registerField("roles", &Profile::roles);
  }
};
//! [claims]

int
main() {
  //! [sign]
  // Issuer: private key bound to its algorithm, identified by its kid
  auto privateKey = anch::crypto::PrivateKey<>::generate(anch::crypto::KeyType::P256);
  anch::jwt::Signer signer(anch::jwt::SigningKey::asymmetric(anch::jwt::Algorithm::ES256, privateKey, "key-1"));
  anch::jwt::Claims claims;
  claims.issuer = "https://idp.example";
  claims.subject = "alice";
  claims.audience = anch::jwt::Audience{{"my-api"}};
  claims.expiration = std::chrono::duration_cast<std::chrono::seconds>(
    (std::chrono::system_clock::now() + std::chrono::minutes(5)).time_since_epoch()).count();
  std::string token = signer.sign(claims, Profile{"Alice", {"admin"}});
  // Public keys are published as a JWK set (jwks_uri of the issuer)
  std::string jwks = anch::jwt::writeJwks({anch::jwt::SigningKey::asymmetric(
	anch::jwt::Algorithm::ES256, privateKey, "key-1").verificationKey()});
  //! [sign]

  //! [verify]
  // Resource server: keys of the issuer, expected issuer and audience
  anch::jwt::VerifierOptions options;
  options.issuer = "https://idp.example";
  options.audiences = {"my-api"};
  anch::jwt::Verifier verifier(anch::jwt::readJwks(jwks), options);
  try {
    anch::jwt::Jwt<Profile> jwt = verifier.verify<Profile>(token);
    std::cout << *jwt.claims.subject << " " << jwt.custom.roles.front() << std::endl;
  } catch(const anch::jwt::JwtError& error) {
    // error.getReason(): MALFORMED, ALGORITHM, KEY, SIGNATURE, EXPIRED, ...
    std::cout << "refused: " << error.what() << std::endl;
  }
  //! [verify]

  //! [jwks]
  // Keys of the issuer read from its jwks_uri (anch::rest::jwksFetcher of anch-rest-jwt), cached and rotated
  auto issuerKeys = std::make_shared<const anch::jwt::RemoteKeySet>([&jwks]() {
    return anch::jwt::JwksDocument{.json = jwks, .maxAge = std::chrono::hours(1)}; // Example only: HTTP request
  }, anch::jwt::RemoteKeySetOptions{.ttl = std::chrono::minutes(10)});
  anch::jwt::Verifier remote(issuerKeys, options); // copies share the cache
  std::cout << *remote.verify<Profile>(token).claims.subject << std::endl;
  //! [jwks]
  return 0;
}

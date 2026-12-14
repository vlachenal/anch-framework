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
#include "jwt/claims.hpp"

#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <utility>

#include "crypto/b2t/base64url.hpp"
#include "crypto/bytes.hpp"
#include "crypto/secretKey.hpp"
#include "json/json.hpp"

using anch::crypto::KeyType;
using anch::crypto::PublicKey;
using anch::crypto::SecretKey;
using anch::jwt::Algorithm;
using anch::jwt::VerificationKey;


namespace {

  /*! JSON Web Key (RFC 7517 section 4, RFC 7518 section 6, RFC 8037 section 2) */
  struct Jwk {
    /*! Key type ( \c RSA , \c EC , \c OKP , \c oct ) */
    std::string kty = {};
    /*! Key identifier */
    std::optional<std::string> kid = std::nullopt;
    /*! Use ( \c sig or \c enc ) */
    std::optional<std::string> use = std::nullopt;
    /*! Algorithm */
    std::optional<std::string> alg = std::nullopt;
    /*! Curve ( \c EC and \c OKP ) */
    std::optional<std::string> crv = std::nullopt;
    /*! RSA modulus */
    std::optional<std::string> n = std::nullopt;
    /*! RSA public exponent */
    std::optional<std::string> e = std::nullopt;
    /*! \c x coordinate ( \c EC ) or public key ( \c OKP ) */
    std::optional<std::string> x = std::nullopt;
    /*! \c y coordinate ( \c EC ) */
    std::optional<std::string> y = std::nullopt;
    /*! Secret ( \c oct ) */
    std::optional<std::string> k = std::nullopt;
  };

  /*! JWK set */
  struct JwkSet {
    /*! Keys */
    std::vector<Jwk> keys = {};
  };

}

/*! \c Jwk description */
template<>
struct anch::Mapping<Jwk> {
  /*!
   * Register fields
   *
   * \param mapper the mapper
   */
  static void
  registerObject(anch::ObjectMapper<Jwk> auto& mapper) {
    mapper
      .registerField("kty", &Jwk::kty)
      .registerField("kid", &Jwk::kid)
      .registerField("use", &Jwk::use)
      .registerField("alg", &Jwk::alg)
      .registerField("crv", &Jwk::crv)
      .registerField("n", &Jwk::n)
      .registerField("e", &Jwk::e)
      .registerField("x", &Jwk::x)
      .registerField("y", &Jwk::y)
      .registerField("k", &Jwk::k);
  }
};

/*! \c JwkSet description */
template<>
struct anch::Mapping<JwkSet> {
  /*!
   * Register fields
   *
   * \param mapper the mapper
   */
  static void
  registerObject(anch::ObjectMapper<JwkSet> auto& mapper) {
    mapper.registerField("keys", &JwkSet::keys);
  }
};

namespace {

  /*!
   * Decode a base64url member
   *
   * \param value the member value
   * \param member the member name
   *
   * \return the bytes
   */
  std::vector<std::byte>
  bytesOf(const std::optional<std::string>& value, const char* member) {
    if(!value) {
      throw std::invalid_argument(std::string("JWK member '") + member + "' is missing");
    }
    try {
      return anch::crypto::Base64Url::decode(*value);
    } catch(const std::invalid_argument&) {
      throw std::invalid_argument(std::string("JWK member '") + member + "' is not base64url");
    }
  }

  /*!
   * Algorithm of a key: its \c alg or the default algorithm of its type
   *
   * \param jwk the key
   * \param fallback the default algorithm
   *
   * \return the algorithm
   */
  Algorithm
  algorithmOf(const Jwk& jwk, Algorithm fallback) {
    if(!jwk.alg) {
      return fallback;
    }
    std::optional<Algorithm> algorithm = anch::jwt::algorithmOf(*jwk.alg);
    if(!algorithm) {
      throw std::invalid_argument("Unsupported JWK algorithm");
    }
    return *algorithm;
  }

  /*!
   * Curve of a key
   *
   * \param jwk the key
   *
   * \return the key type and the default algorithm
   */
  std::pair<KeyType, Algorithm>
  curveOf(const Jwk& jwk) {
    const std::string curve = jwk.crv.value_or("");
    if(curve == "P-256") {
      return {KeyType::P256, Algorithm::ES256};
    }
    if(curve == "P-384") {
      return {KeyType::P384, Algorithm::ES384};
    }
    if(curve == "P-521") {
      return {KeyType::P521, Algorithm::ES512};
    }
    throw std::invalid_argument("Unsupported JWK curve");
  }

  /*!
   * Verification key of a JWK
   *
   * \param jwk the key
   *
   * \return the key
   *
   * \throw std::invalid_argument invalid or unsupported key
   */
  VerificationKey
  keyOf(const Jwk& jwk) {
    if(jwk.use && *jwk.use != "sig") {
      throw std::invalid_argument("JWK is not a signature key");
    }
    if(jwk.kty == "RSA") {
      Algorithm algorithm = algorithmOf(jwk, Algorithm::RS256);
      return VerificationKey::asymmetric(algorithm, PublicKey<>::fromRsa(bytesOf(jwk.n, "n"), bytesOf(jwk.e, "e")),
					 jwk.kid);
    }
    if(jwk.kty == "EC") {
      auto [type, fallback] = curveOf(jwk);
      return VerificationKey::asymmetric(algorithmOf(jwk, fallback),
					 PublicKey<>::fromEc(type, bytesOf(jwk.x, "x"), bytesOf(jwk.y, "y")),
					 jwk.kid);
    }
    if(jwk.kty == "OKP") {
      if(jwk.crv.value_or("") != "Ed25519") {
	throw std::invalid_argument("Unsupported JWK curve");
      }
      return VerificationKey::asymmetric(algorithmOf(jwk, Algorithm::EDDSA),
					 PublicKey<>::fromEd25519(bytesOf(jwk.x, "x")), jwk.kid);
    }
    if(jwk.kty == "oct") {
      std::vector<std::byte> secret = bytesOf(jwk.k, "k");
      auto key = std::make_shared<const SecretKey>(secret);
      anch::crypto::secureErase(secret);
      return VerificationKey::hmac(algorithmOf(jwk, Algorithm::HS256), std::move(key), jwk.kid);
    }
    throw std::invalid_argument("Unsupported JWK type");
  }

  /*!
   * Read JSON
   *
   * \tparam T the object type
   *
   * \param json the JSON text
   *
   * \return the object
   */
  template<typename T>
  T
  read(std::string_view json) {
    std::istringstream input{std::string(json)};
    try {
      return anch::json::deserialize<T>(input, anch::jwt::detail::claimsOptions());
    } catch(const anch::json::MappingError& error) {
      throw std::invalid_argument(std::string("Invalid JWK JSON: ") + error.what());
    }
  }

}


VerificationKey
anch::jwt::readJwk(std::string_view json) {
  return keyOf(read<Jwk>(json));
}

std::vector<VerificationKey>
anch::jwt::readJwks(std::string_view json) {
  std::vector<VerificationKey> keys;
  for(const Jwk& jwk : read<JwkSet>(json).keys) {
    try {
      keys.push_back(keyOf(jwk));
    } catch(const std::invalid_argument&) {
      // Keys which can not be used are ignored (RFC 7517 section 5): the other keys of the set stay usable
    }
  }
  return keys;
}

std::string
anch::jwt::writeJwks(const std::vector<VerificationKey>& keys) {
  JwkSet set;
  for(const VerificationKey& key : keys) {
    const PublicKey<>* publicKey = key.getPublicKey();
    if(publicKey == nullptr) {
      throw std::invalid_argument("HMAC secrets are not published");
    }
    Jwk jwk;
    jwk.kid = key.getId();
    jwk.use = "sig";
    jwk.alg = std::string(anch::jwt::name(key.getAlgorithm()));
    switch(publicKey->type()) {
    case KeyType::RSA:
      jwk.kty = "RSA";
      jwk.n = anch::crypto::Base64Url::encode(publicKey->rsaModulus());
      jwk.e = anch::crypto::Base64Url::encode(publicKey->rsaExponent());
      break;
    case KeyType::ED25519:
      jwk.kty = "OKP";
      jwk.crv = "Ed25519";
      jwk.x = anch::crypto::Base64Url::encode(publicKey->ed25519());
      break;
    default:
      jwk.kty = "EC";
      jwk.crv = (publicKey->type() == KeyType::P256) ? "P-256"
	: (publicKey->type() == KeyType::P384) ? "P-384"
	: "P-521";
      jwk.x = anch::crypto::Base64Url::encode(publicKey->ecX());
      jwk.y = anch::crypto::Base64Url::encode(publicKey->ecY());
    }
    set.keys.push_back(std::move(jwk));
  }
  return anch::json::serialize(set, anch::jwt::detail::claimsOptions());
}

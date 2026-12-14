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
#include "jwt/keys.hpp"

#include <stdexcept>
#include <utility>

#include "crypto/bytes.hpp"
#include "crypto/mac.hpp"
#include "crypto/signature.hpp"

using anch::crypto::Ecdsa;
using anch::crypto::Ed25519;
using anch::crypto::Hmac;
using anch::crypto::KeyType;
using anch::crypto::Mac;
using anch::crypto::P256;
using anch::crypto::P384;
using anch::crypto::P521;
using anch::crypto::PrivateKey;
using anch::crypto::PublicKey;
using anch::crypto::RsaPkcs1;
using anch::crypto::RsaPss;
using anch::crypto::SecretKey;
using anch::crypto::Sha256;
using anch::crypto::Sha384;
using anch::crypto::Sha512;
using anch::crypto::Signature;
using anch::jwt::Algorithm;
using anch::jwt::SigningKey;
using anch::jwt::VerificationKey;


namespace {

  /*! Smallest RSA key size (RFC 7518 section 3.3) */
  constexpr std::size_t RSA_MIN_BITS = 2048;

  /*!
   * HMAC algorithm
   *
   * \param algorithm the algorithm
   *
   * \return the hash size, 0 when it is not an HMAC algorithm
   */
  std::size_t
  hmacSize(Algorithm algorithm) {
    switch(algorithm) {
    case Algorithm::HS256:
      return Sha256::size;
    case Algorithm::HS384:
      return Sha384::size;
    case Algorithm::HS512:
      return Sha512::size;
    default:
      return 0;
    }
  }

  /*!
   * Check an HMAC secret
   *
   * \param algorithm the algorithm
   * \param secret the secret
   */
  void
  checkSecret(Algorithm algorithm, const std::shared_ptr<const SecretKey>& secret) {
    const std::size_t size = hmacSize(algorithm);
    if(size == 0) {
      throw std::invalid_argument("Not an HMAC algorithm");
    }
    if(!secret || secret->size() < size) {
      throw std::invalid_argument("HMAC secret is smaller than the hash of the algorithm");
    }
  }

  /*!
   * Check the type of an asymmetric key
   *
   * \param algorithm the algorithm
   * \param type the key type
   * \param bits the key size
   */
  void
  checkKey(Algorithm algorithm, KeyType type, std::size_t bits) {
    bool valid = false;
    switch(algorithm) {
    case Algorithm::RS256:
    case Algorithm::RS384:
    case Algorithm::RS512:
    case Algorithm::PS256:
    case Algorithm::PS384:
    case Algorithm::PS512:
      valid = (type == KeyType::RSA);
      if(valid && bits < RSA_MIN_BITS) {
	throw std::invalid_argument("RSA keys of less than 2048 bits are refused");
      }
      break;
    case Algorithm::ES256:
      valid = (type == KeyType::P256);
      break;
    case Algorithm::ES384:
      valid = (type == KeyType::P384);
      break;
    case Algorithm::ES512:
      valid = (type == KeyType::P521);
      break;
    case Algorithm::EDDSA:
      valid = (type == KeyType::ED25519);
      break;
    default:
      throw std::invalid_argument("HMAC algorithm needs a secret");
    }
    if(!valid) {
      throw std::invalid_argument("Key is not a key of the algorithm");
    }
  }

  /*!
   * HMAC of data
   *
   * \param algorithm the algorithm
   * \param secret the secret
   * \param data the data
   *
   * \return the code
   */
  std::vector<std::byte>
  hmac(Algorithm algorithm, const SecretKey& secret, std::string_view data) {
    auto code = [&]<typename H>() {
      auto output = Mac<Hmac<H>>::of(secret, data);
      return std::vector<std::byte>(output.begin(), output.end());
    };
    switch(algorithm) {
    case Algorithm::HS256:
      return code.template operator()<Sha256>();
    case Algorithm::HS384:
      return code.template operator()<Sha384>();
    default:
      return code.template operator()<Sha512>();
    }
  }

}


// Verification key +
VerificationKey::VerificationKey(Algorithm algorithm, std::optional<std::string> id):
  _algorithm(algorithm),
  _id(std::move(id)),
  _secret(),
  _publicKey() {
  // Nothing to do
}

VerificationKey
VerificationKey::hmac(Algorithm algorithm, std::shared_ptr<const SecretKey> secret, std::optional<std::string> id) {
  checkSecret(algorithm, secret);
  VerificationKey key(algorithm, std::move(id));
  key._secret = std::move(secret);
  return key;
}

VerificationKey
VerificationKey::asymmetric(Algorithm algorithm, PublicKey<> publicKey, std::optional<std::string> id) {
  checkKey(algorithm, publicKey.type(), publicKey.bits());
  VerificationKey key(algorithm, std::move(id));
  key._publicKey.emplace(std::move(publicKey));
  return key;
}

bool
VerificationKey::verify(std::string_view data, std::span<const std::byte> signature) const {
  if(_secret) {
    return anch::crypto::constantTimeEquals(::hmac(_algorithm, *_secret, data), signature);
  }
  const PublicKey<>& key = *_publicKey;
  switch(_algorithm) {
  case Algorithm::RS256:
    return Signature<RsaPkcs1<Sha256>>::verify(key, data, signature);
  case Algorithm::RS384:
    return Signature<RsaPkcs1<Sha384>>::verify(key, data, signature);
  case Algorithm::RS512:
    return Signature<RsaPkcs1<Sha512>>::verify(key, data, signature);
  case Algorithm::PS256:
    return Signature<RsaPss<Sha256>>::verify(key, data, signature);
  case Algorithm::PS384:
    return Signature<RsaPss<Sha384>>::verify(key, data, signature);
  case Algorithm::PS512:
    return Signature<RsaPss<Sha512>>::verify(key, data, signature);
  case Algorithm::ES256:
    return Signature<Ecdsa<P256, Sha256>>::verify(key, data, signature);
  case Algorithm::ES384:
    return Signature<Ecdsa<P384, Sha384>>::verify(key, data, signature);
  case Algorithm::ES512:
    return Signature<Ecdsa<P521, Sha512>>::verify(key, data, signature);
  case Algorithm::EDDSA:
    return Signature<Ed25519>::verify(key, data, signature);
  default:
    return false;
  }
}

Algorithm
VerificationKey::getAlgorithm() const noexcept {
  return _algorithm;
}

const std::optional<std::string>&
VerificationKey::getId() const noexcept {
  return _id;
}

const PublicKey<>*
VerificationKey::getPublicKey() const noexcept {
  return _publicKey ? &*_publicKey : nullptr;
}
// Verification key -


// Signing key +
SigningKey::SigningKey(Algorithm algorithm, std::optional<std::string> id):
  _algorithm(algorithm),
  _id(std::move(id)),
  _secret(),
  _privateKey() {
  // Nothing to do
}

SigningKey
SigningKey::hmac(Algorithm algorithm, std::shared_ptr<const SecretKey> secret, std::optional<std::string> id) {
  checkSecret(algorithm, secret);
  SigningKey key(algorithm, std::move(id));
  key._secret = std::move(secret);
  return key;
}

SigningKey
SigningKey::asymmetric(Algorithm algorithm, PrivateKey<> privateKey, std::optional<std::string> id) {
  checkKey(algorithm, privateKey.type(), privateKey.bits());
  SigningKey key(algorithm, std::move(id));
  key._privateKey.emplace(std::move(privateKey));
  return key;
}

std::vector<std::byte>
SigningKey::sign(std::string_view data) const {
  if(_secret) {
    return ::hmac(_algorithm, *_secret, data);
  }
  const PrivateKey<>& key = *_privateKey;
  switch(_algorithm) {
  case Algorithm::RS256:
    return Signature<RsaPkcs1<Sha256>>::sign(key, data);
  case Algorithm::RS384:
    return Signature<RsaPkcs1<Sha384>>::sign(key, data);
  case Algorithm::RS512:
    return Signature<RsaPkcs1<Sha512>>::sign(key, data);
  case Algorithm::PS256:
    return Signature<RsaPss<Sha256>>::sign(key, data);
  case Algorithm::PS384:
    return Signature<RsaPss<Sha384>>::sign(key, data);
  case Algorithm::PS512:
    return Signature<RsaPss<Sha512>>::sign(key, data);
  case Algorithm::ES256:
    return Signature<Ecdsa<P256, Sha256>>::sign(key, data);
  case Algorithm::ES384:
    return Signature<Ecdsa<P384, Sha384>>::sign(key, data);
  case Algorithm::ES512:
    return Signature<Ecdsa<P521, Sha512>>::sign(key, data);
  default:
    return Signature<Ed25519>::sign(key, data);
  }
}

VerificationKey
SigningKey::verificationKey() const {
  if(_secret) {
    return VerificationKey::hmac(_algorithm, _secret, _id);
  }
  return VerificationKey::asymmetric(_algorithm, _privateKey->publicKey(), _id);
}

Algorithm
SigningKey::getAlgorithm() const noexcept {
  return _algorithm;
}

const std::optional<std::string>&
SigningKey::getId() const noexcept {
  return _id;
}
// Signing key -

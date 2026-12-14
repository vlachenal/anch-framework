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
#include "jwt/algorithm.hpp"
#include "jwt/jwk.hpp"
#include "jwt/signer.hpp"
#include "jwt/verifier.hpp"

#include <chrono>
#include <format>
#include <functional>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "crypto/keys.hpp"
#include "crypto/secretKey.hpp"
#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::crypto::KeyType;
using anch::crypto::PrivateKey;
using anch::crypto::PublicKey;
using anch::crypto::SecretKey;
using anch::jwt::Algorithm;
using anch::jwt::Claims;
using anch::jwt::JwtError;
using anch::jwt::Reason;
using anch::jwt::Signer;
using anch::jwt::SigningKey;
using anch::jwt::VerificationKey;
using anch::jwt::Verifier;
using anch::jwt::VerifierOptions;


// Custom claims +
/*! Custom claims of the tests */
struct Profile {
  /*! User name */
  std::string name;
  /*! Roles */
  std::vector<std::string> roles;
};

/*! \c Profile description */
template<>
struct anch::Mapping<Profile> {
  /*!
   * Register fields
   *
   * \param mapper the mapper
   */
  static void
  registerObject(anch::ObjectMapper<Profile> auto& mapper) {
    mapper
      .registerField("name", &Profile::name)
      .registerField("roles", &Profile::roles);
  }
};

/*! Custom claim of RFC 7515 appendix A.1 */
struct Root {
  /*! Root flag */
  bool root = false;
};

/*! \c Root description */
template<>
struct anch::Mapping<Root> {
  /*!
   * Register fields
   *
   * \param mapper the mapper
   */
  static void
  registerObject(anch::ObjectMapper<Root> auto& mapper) {
    mapper.registerField("http://example.com/is_root", &Root::root);
  }
};
// Custom claims -


// Vectors +
namespace {

  /*! RFC 7515 appendix A.1: JWS with HMAC SHA-256 */
  const std::string_view RFC7515_TOKEN =
    "eyJ0eXAiOiJKV1QiLA0KICJhbGciOiJIUzI1NiJ9"
    ".eyJpc3MiOiJqb2UiLA0KICJleHAiOjEzMDA4MTkzODAsDQogImh0dHA6Ly9leGFtcGxlLmNvbS9pc19yb290Ijp0cnVlfQ"
    ".dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk";

  /*! RFC 7515 appendix A.1: HMAC key */
  const std::string_view RFC7515_JWK =
    R"({"kty":"oct","k":"AyM1SysPpbyDfgZld3umj1qzKObwVMkoqQ-EstJQLr_T-1qS0gZH75aKtMN3Yj0iPS4hcgUuTwjAzZr1Z9CAow"})";

  /*! RS256 token signed with the openssl command */
  const std::string_view RS256_TOKEN =
    "eyJhbGciOiJSUzI1NiIsInR5cCI6IkpXVCIsImtpZCI6InJzMjU2In0.eyJpc3MiOiJodHRwczovL2lkcC5leGFtcGxlIiwic3Vi"
    "IjoiYWxpY2UiLCJhdWQiOlsiYW5jaCIsIm90aGVyIl0sImV4cCI6NDEwMjQ0NDgwMCwiaWF0IjoxNzAwMDAwMDAwLCJuYW1lIjoi"
    "QWxpY2UiLCJyb2xlcyI6WyJhZG1pbiIsInVzZXIiXX0.ev92t3RR-SULdVnZjmuJ8xQT41dZhvibKVvh-dTuHUBKG8_7CzZO3whA"
    "BI_AGUjqtZKf6fWnCvNEywKY5_7yog6FPgxw84E0OnDyrBZ0UPs436heFfSRyhN7_CgwN5tNOEXlVgXp4uIdPbHLo6CfkbgVO83k"
    "4e1A4DpP0fRNhzV4QGx5dsP-BpA_APqOs3G8v0PP0PJruRt6P-vi3x2OYZhA_H-33rMsgvr6iTQ24v0xFaks0uXNjQSRpJVH5QZJ"
    "GuDExPq8e1nvyP77tIH1-otThp6dSOAsg9APJ2KH8WqXb4A8TTYMphYst0mXEWMOcxyeOI7HFJbCXCUT3_Cigg";

  /*! PS256 token signed with the openssl command */
  const std::string_view PS256_TOKEN =
    "eyJhbGciOiJQUzI1NiIsInR5cCI6IkpXVCIsImtpZCI6InBzMjU2In0.eyJpc3MiOiJodHRwczovL2lkcC5leGFtcGxlIiwic3Vi"
    "IjoiYWxpY2UiLCJhdWQiOlsiYW5jaCIsIm90aGVyIl0sImV4cCI6NDEwMjQ0NDgwMCwiaWF0IjoxNzAwMDAwMDAwLCJuYW1lIjoi"
    "QWxpY2UiLCJyb2xlcyI6WyJhZG1pbiIsInVzZXIiXX0.Smo1hIYlvl8hRyqN2r2cNQBG4ueUNOp_ZSWoARoHmzC9EIXrTrBJiGm8"
    "M7ut1DcmF8Wkc2boGKPuyl4L5FOmA3MqVs2E_QJk-S9cmlRkbmcmBfhDt0GIJLSL-YKNOAigqIppKVLlHKO97XDLzGtwtc5RlUOj"
    "hFl7BM-u4I1X3PH_VNpCITTJtsErOEBwuwvgl-VcuxzUv8wVKgvQYWlb9MExOw6wNBMTlHYNOJqbumYjYMa_t_htLk5dHHcWdcQe"
    "ddcWbWtrPHFRL7uHQ1P_fzi6-PztXzSSCQz_bfR6FmbnbBvj_BD5ONbS2-MDBmz6cTCQUWLrv0N0BgcOuq0f9A";

  /*! ES256 token signed with the openssl command */
  const std::string_view ES256_TOKEN =
    "eyJhbGciOiJFUzI1NiIsInR5cCI6IkpXVCIsImtpZCI6ImVzMjU2In0.eyJpc3MiOiJodHRwczovL2lkcC5leGFtcGxlIiwic3Vi"
    "IjoiYWxpY2UiLCJhdWQiOlsiYW5jaCIsIm90aGVyIl0sImV4cCI6NDEwMjQ0NDgwMCwiaWF0IjoxNzAwMDAwMDAwLCJuYW1lIjoi"
    "QWxpY2UiLCJyb2xlcyI6WyJhZG1pbiIsInVzZXIiXX0.1UBvcOldt41uGc-sr-8At7XQw9DRM__nSJjEEqti-bGwVOgGAgZAyZfL"
    "QeQCN2XXgPQqttOBuRGj3ZxLyL_Wag";

  /*! EdDSA token signed with the openssl command */
  const std::string_view EDDSA_TOKEN =
    "eyJhbGciOiJFZERTQSIsInR5cCI6IkpXVCIsImtpZCI6ImVkZHNhIn0.eyJpc3MiOiJodHRwczovL2lkcC5leGFtcGxlIiwic3Vi"
    "IjoiYWxpY2UiLCJhdWQiOlsiYW5jaCIsIm90aGVyIl0sImV4cCI6NDEwMjQ0NDgwMCwiaWF0IjoxNzAwMDAwMDAwLCJuYW1lIjoi"
    "QWxpY2UiLCJyb2xlcyI6WyJhZG1pbiIsInVzZXIiXX0.JfD_bxXvUzb3xBg2V7xrbzIIoJftHxDa5tAh7LswuVVNapHN7x7YVCy8"
    "OoxXFTsN0g5TDgm1fiZ0xuRDeI0nAg";

  /*! Public key of the openssl tokens */
  const std::string_view RSA_PUBLIC =
    "-----BEGIN PUBLIC KEY-----\n"
    "MIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEArcgAFb6YJnfXfRT/fMIR\n"
    "H0nfWQWeA+OvyylS61XG/+QdP0GMmnn6C8ogOamkedhE5i9IikJ5t5iA6R6FKijj\n"
    "39mkgllbN53HSWpvRiuslFc3MMap4NoWhC6J41e2UzhgurXjtGFn5Lyelk1eo0zA\n"
    "hx+fa1Rn+UCdD96XVtxmfcYWWGwOB8djgSw9SHyPdzCp/i57x5VYkmbzfMkkHzSD\n"
    "lUVi48WC7lXq+xbQAquw2uglj490HTRKZcZFQDP9gKggi5nqzolFDDOnprmCIE1A\n"
    "hGS07fgqdcD7qRdW9SxynnMtaCbgKK8NcidLMCkAjiJudEgDh0T6K0p9O48U7DGN\n"
    "OwIDAQAB\n"
    "-----END PUBLIC KEY-----\n";

  /*! Public key of the openssl tokens */
  const std::string_view EC_PUBLIC =
    "-----BEGIN PUBLIC KEY-----\n"
    "MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEPR6afXAa6uUESvgPNvqpAmORLBQ/\n"
    "cREwDQUGPoHnG64O6gGmQWPJy1DbgZPtxKAiCeHgHXhv84QaU/LIQssaMw==\n"
    "-----END PUBLIC KEY-----\n";

  /*! Public key of the openssl tokens */
  const std::string_view ED_PUBLIC =
    "-----BEGIN PUBLIC KEY-----\n"
    "MCowBQYDK2VwAyEALRM9uM8wg2ruo8oJwl7BCYdV5AaLFY3obfV49PkUtGE=\n"
    "-----END PUBLIC KEY-----\n";
}
// Vectors -


// Helpers +
/*!
 * Clock at a time
 *
 * \param seconds the seconds since the epoch
 *
 * \return the clock
 */
std::function<std::chrono::system_clock::time_point()>
clockAt(std::int64_t seconds) {
  return [seconds]() { return std::chrono::system_clock::time_point(std::chrono::seconds(seconds)); };
}

/*!
 * Check that a token is refused for a reason
 *
 * \param what the checked token
 * \param verifier the verifier
 * \param token the token
 * \param reason the expected reason
 */
void
checkRefused(std::string_view what, const Verifier& verifier, std::string_view token, Reason reason) {
  try {
    verifier.check(token);
  } catch(const JwtError& error) {
    anch::ut::assertThat(error.getReason() == reason, "{}: unexpected reason ({})", what, error.what());
    return;
  }
  anch::ut::assertThat(false, "{}: token accepted", what);
}

/*!
 * Check that a function throws \c std::invalid_argument
 *
 * \param what the checked call
 * \param function the function
 */
void
checkInvalid(std::string_view what, const std::function<void()>& function) {
  try {
    function();
  } catch(const std::invalid_argument&) {
    return;
  }
  anch::ut::assertThat(false, "{}: std::invalid_argument expected", what);
}

/*!
 * Random HMAC secret
 *
 * \param size the secret size
 *
 * \return the secret
 */
std::shared_ptr<const SecretKey>
secret(std::size_t size = 32) {
  return std::make_shared<const SecretKey>(SecretKey::generate(size));
}

/*!
 * Claims valid until 2100
 *
 * \return the claims
 */
Claims
validClaims() {
  Claims claims;
  claims.issuer = "https://idp.example";
  claims.subject = "alice";
  claims.audience = anch::jwt::Audience{{"anch"}};
  claims.expiration = 4102444800;
  return claims;
}

/*!
 * Token of a header and a payload (JSON) with a fake signature
 *
 * \param header the header JSON
 * \param payload the payload JSON
 * \param signature the signature (base64url)
 *
 * \return the token
 */
std::string
forge(std::string_view header, std::string_view payload, std::string_view signature = "c2ln") {
  auto encode = [](std::string_view text) {
    std::string out;
    static constexpr std::string_view ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::size_t i = 0;
    for( ; i + 2 < text.size() ; i += 3) {
      unsigned v = (static_cast<unsigned>(static_cast<unsigned char>(text[i])) << 16)
	| (static_cast<unsigned>(static_cast<unsigned char>(text[i + 1])) << 8)
	| static_cast<unsigned>(static_cast<unsigned char>(text[i + 2]));
      out += ALPHABET[(v >> 18) & 63];
      out += ALPHABET[(v >> 12) & 63];
      out += ALPHABET[(v >> 6) & 63];
      out += ALPHABET[v & 63];
    }
    if(i + 1 == text.size()) {
      unsigned v = static_cast<unsigned>(static_cast<unsigned char>(text[i])) << 16;
      out += ALPHABET[(v >> 18) & 63];
      out += ALPHABET[(v >> 12) & 63];
    } else if(i + 2 == text.size()) {
      unsigned v = (static_cast<unsigned>(static_cast<unsigned char>(text[i])) << 16)
	| (static_cast<unsigned>(static_cast<unsigned char>(text[i + 1])) << 8);
      out += ALPHABET[(v >> 18) & 63];
      out += ALPHABET[(v >> 12) & 63];
      out += ALPHABET[(v >> 6) & 63];
    }
    return out;
  };
  return encode(header) + '.' + encode(payload) + '.' + std::string(signature);
}
// Helpers -


// Tests +
void
testAlgorithms() {
  for(Algorithm algorithm : {Algorithm::HS256, Algorithm::RS512, Algorithm::PS384, Algorithm::ES512, Algorithm::EDDSA}) {
    anch::ut::assertThat(anch::jwt::algorithmOf(anch::jwt::name(algorithm)) == algorithm, "algorithm {}",
			 anch::jwt::name(algorithm));
  }
  anch::ut::assertThat(anch::jwt::name(Algorithm::EDDSA) == "EdDSA", "EdDSA name");
  anch::ut::assertThat(!anch::jwt::algorithmOf("none"), "none is not an algorithm");
  anch::ut::assertThat(!anch::jwt::algorithmOf("hs256"), "names are case sensitive");
}

void
testRfc7515() {
  VerifierOptions options;
  options.clock = clockAt(1300819300);
  Verifier verifier({anch::jwt::readJwk(RFC7515_JWK)}, options);
  anch::jwt::Jwt<Root> jwt = verifier.verify<Root>(RFC7515_TOKEN);
  anch::ut::assertThat(jwt.header.algorithm == "HS256" && jwt.header.type == "JWT", "RFC 7515 header");
  anch::ut::assertThat(jwt.claims.issuer == "joe" && jwt.claims.expiration == 1300819380, "RFC 7515 claims");
  anch::ut::assertThat(jwt.custom.root, "RFC 7515 custom claim");
  // Expired now
  checkRefused("RFC 7515 now", Verifier({anch::jwt::readJwk(RFC7515_JWK)}), RFC7515_TOKEN, Reason::EXPIRED);
}

void
testOpensslTokens() {
  VerifierOptions options;
  options.issuer = "https://idp.example";
  options.audiences = {"anch"};
  Verifier verifier({
      VerificationKey::asymmetric(Algorithm::RS256, PublicKey<>::fromPem(RSA_PUBLIC), "rs256"),
      VerificationKey::asymmetric(Algorithm::PS256, PublicKey<>::fromPem(RSA_PUBLIC), "ps256"),
      VerificationKey::asymmetric(Algorithm::ES256, PublicKey<>::fromPem(EC_PUBLIC), "es256"),
      VerificationKey::asymmetric(Algorithm::EDDSA, PublicKey<>::fromPem(ED_PUBLIC), "eddsa"),
    }, options);
  for(std::string_view token : {RS256_TOKEN, PS256_TOKEN, ES256_TOKEN, EDDSA_TOKEN}) {
    anch::jwt::Jwt<Profile> jwt = verifier.verify<Profile>(token);
    anch::ut::assertThat(jwt.claims.subject == "alice" && jwt.claims.audience
			 && jwt.claims.audience->values == std::vector<std::string>{"anch", "other"},
			 "{}: claims", jwt.header.algorithm);
    anch::ut::assertThat(jwt.custom.name == "Alice" && jwt.custom.roles == std::vector<std::string>{"admin", "user"},
			 "{}: custom claims", jwt.header.algorithm);
  }
}

void
testRoundTrip() {
  const std::vector<SigningKey> keys = {
    SigningKey::hmac(Algorithm::HS256, secret(32), "hs256"),
    SigningKey::hmac(Algorithm::HS512, secret(64)),
    SigningKey::asymmetric(Algorithm::RS384, PrivateKey<>::generate(KeyType::RSA, 2048), "rs384"),
    SigningKey::asymmetric(Algorithm::PS512, PrivateKey<>::generate(KeyType::RSA, 2048)),
    SigningKey::asymmetric(Algorithm::ES384, PrivateKey<>::generate(KeyType::P384), "es384"),
    SigningKey::asymmetric(Algorithm::ES512, PrivateKey<>::generate(KeyType::P521)),
    SigningKey::asymmetric(Algorithm::EDDSA, PrivateKey<>::generate(KeyType::ED25519), "eddsa"),
  };
  for(const SigningKey& key : keys) {
    const std::string_view alg = anch::jwt::name(key.getAlgorithm());
    std::string token = Signer(key).sign(validClaims(), Profile{"Alice", {"admin"}});
    Verifier verifier({key.verificationKey()});
    anch::jwt::Jwt<Profile> jwt = verifier.verify<Profile>(token);
    anch::ut::assertThat(jwt.header.algorithm == alg && jwt.header.keyId == key.getId(), "{}: header", alg);
    anch::ut::assertThat(jwt.claims.subject == "alice" && jwt.claims.issuer == "https://idp.example", "{}: claims", alg);
    anch::ut::assertThat(jwt.custom.name == "Alice" && jwt.custom.roles.size() == 1, "{}: custom claims", alg);
    // Registered claims only
    anch::jwt::Jwt<> registered = verifier.verify(Signer(key).sign(validClaims()));
    anch::ut::assertThat(registered.claims.audience->values.front() == "anch", "{}: audience", alg);
  }
  // Payload: registered claims then custom claims, a single audience is a string
  std::string token = Signer(keys.front()).sign(validClaims(), Profile{"Bob", {}});
  std::string payload = Verifier({keys.front().verificationKey()}).check(token).payload;
  anch::ut::assertThat(payload == R"({"iss":"https://idp.example","sub":"alice","aud":"anch","exp":4102444800,)"
		       R"("name":"Bob"})", "payload: {}", payload);
}

void
testRefused() {
  SigningKey key = SigningKey::asymmetric(Algorithm::RS256, PrivateKey<>::generate(KeyType::RSA, 2048), "main");
  Verifier verifier({key.verificationKey()});
  const std::string token = Signer(key).sign(validClaims());
  // Algorithms
  checkRefused("alg none", verifier, forge(R"({"alg":"none"})", R"({"sub":"x"})", ""), Reason::ALGORITHM);
  checkRefused("alg none signed", verifier, forge(R"({"alg":"none"})", R"({"sub":"x"})"), Reason::ALGORITHM);
  checkRefused("unknown alg", verifier, forge(R"({"alg":"XX256"})", R"({"sub":"x"})"), Reason::ALGORITHM);
  checkRefused("other alg", verifier, forge(R"({"alg":"ES256"})", R"({"sub":"x"})"), Reason::ALGORITHM);
  // HS256 token signed with the RSA public key as secret (algorithm confusion)
  std::vector<std::byte> der = key.verificationKey().getPublicKey()->toDer();
  SigningKey confused = SigningKey::hmac(Algorithm::HS256, std::make_shared<const SecretKey>(der), "main");
  checkRefused("algorithm confusion", verifier, Signer(confused).sign(validClaims()), Reason::ALGORITHM);
  // Keys
  checkRefused("unknown kid", verifier, forge(R"({"alg":"RS256","kid":"other"})", R"({"sub":"x"})"), Reason::KEY);
  checkRefused("wrong signature", verifier, forge(R"({"alg":"RS256","kid":"main"})", R"({"sub":"x"})"),
	       Reason::SIGNATURE);
  std::string modified = token;
  modified[token.find('.') + 2] ^= 1;
  checkRefused("modified payload", verifier, modified, Reason::SIGNATURE);
  // Form
  checkRefused("two parts", verifier, token.substr(0, token.rfind('.')), Reason::MALFORMED);
  checkRefused("four parts", verifier, token + ".x", Reason::MALFORMED);
  checkRefused("padding", verifier, token + "=", Reason::MALFORMED);
  checkRefused("invalid character", verifier, "e+." + token.substr(token.find('.') + 1), Reason::MALFORMED);
  checkRefused("not canonical base64url", verifier, token.substr(0, token.size() - 1) + "B", Reason::MALFORMED);
  checkRefused("header not JSON", verifier, forge("alg", "{}"), Reason::MALFORMED);
  checkRefused("critical header", verifier, forge(R"({"alg":"RS256","crit":["exp"]})", "{}"), Reason::MALFORMED);
  VerifierOptions small;
  small.maxSize = 64;
  checkRefused("too large", Verifier({key.verificationKey()}, small), token, Reason::MALFORMED);
  // Claims of the wrong type
  SigningKey hmac = SigningKey::hmac(Algorithm::HS256, secret());
  checkRefused("exp is a string", Verifier({hmac.verificationKey()}),
	       Signer(hmac).signJson(Claims(), R"({"exp":"tomorrow"})"), Reason::CLAIMS);
  try {
    Verifier({hmac.verificationKey()}).verify<Profile>(Signer(hmac).signJson(validClaims(), R"({"roles":"admin"})"));
    anch::ut::assertThat(false, "custom claim of the wrong type accepted");
  } catch(const JwtError& error) {
    anch::ut::assertThat(error.getReason() == Reason::CLAIMS, "custom claim reason: {}", error.what());
  }
}

void
testDates() {
  SigningKey key = SigningKey::hmac(Algorithm::HS256, secret());
  Claims claims;
  claims.expiration = 1000;
  claims.notBefore = 500;
  const std::string token = Signer(key).sign(claims);
  auto verifierAt = [&](std::int64_t now, bool requireExpiration = true) {
    VerifierOptions options;
    options.clock = clockAt(now);
    options.requireExpiration = requireExpiration;
    return Verifier({key.verificationKey()}, options);
  };
  verifierAt(999).check(token);
  verifierAt(1059).check(token); // leeway of 60 seconds
  checkRefused("expired", verifierAt(1060), token, Reason::EXPIRED);
  verifierAt(440).check(token);
  checkRefused("not before", verifierAt(439), token, Reason::NOT_YET_VALID);
  const std::string noExpiration = Signer(key).sign(Claims());
  checkRefused("no expiration", verifierAt(0), noExpiration, Reason::EXPIRED);
  verifierAt(0, false).check(noExpiration);
  // Extreme values do not overflow
  Claims extreme;
  extreme.expiration = std::numeric_limits<std::int64_t>::min();
  checkRefused("minimal expiration", verifierAt(0), Signer(key).sign(extreme), Reason::EXPIRED);
  extreme.expiration = std::numeric_limits<std::int64_t>::max();
  extreme.notBefore = std::numeric_limits<std::int64_t>::max();
  checkRefused("maximal not before", verifierAt(0), Signer(key).sign(extreme), Reason::NOT_YET_VALID);
}

void
testIssuerAudience() {
  SigningKey key = SigningKey::hmac(Algorithm::HS256, secret());
  VerifierOptions options;
  options.issuer = "https://idp.example";
  options.audiences = {"api", "anch"};
  Verifier verifier({key.verificationKey()}, options);
  verifier.check(Signer(key).sign(validClaims()));
  Claims claims = validClaims();
  claims.audience = anch::jwt::Audience{{"other", "api"}};
  verifier.check(Signer(key).sign(claims));
  claims.audience = anch::jwt::Audience{{"other"}};
  checkRefused("other audience", verifier, Signer(key).sign(claims), Reason::AUDIENCE);
  claims.audience.reset();
  checkRefused("no audience", verifier, Signer(key).sign(claims), Reason::AUDIENCE);
  claims = validClaims();
  claims.issuer = "https://evil.example";
  checkRefused("other issuer", verifier, Signer(key).sign(claims), Reason::ISSUER);
  claims.issuer.reset();
  checkRefused("no issuer", verifier, Signer(key).sign(claims), Reason::ISSUER);
}

void
testKeys() {
  checkInvalid("small HMAC secret", []() { SigningKey::hmac(Algorithm::HS256, secret(31)); });
  checkInvalid("small HS512 secret", []() { VerificationKey::hmac(Algorithm::HS512, secret(32)); });
  checkInvalid("null secret", []() { VerificationKey::hmac(Algorithm::HS256, nullptr); });
  checkInvalid("RSA algorithm with a secret", []() { VerificationKey::hmac(Algorithm::RS256, secret()); });
  checkInvalid("HMAC algorithm with a public key", []() {
    VerificationKey::asymmetric(Algorithm::HS256, PublicKey<>::fromPem(EC_PUBLIC));
  });
  checkInvalid("ES384 with a P-256 key", []() {
    VerificationKey::asymmetric(Algorithm::ES384, PublicKey<>::fromPem(EC_PUBLIC));
  });
  checkInvalid("RS256 with an EC key", []() {
    SigningKey::asymmetric(Algorithm::RS256, PrivateKey<>::generate(KeyType::P256));
  });
  checkInvalid("verifier without key", []() { Verifier(std::vector<VerificationKey>{}); });
  checkInvalid("verifier without key set", []() { Verifier(std::shared_ptr<const anch::jwt::KeySet>()); });
  checkInvalid("custom claims not an object", []() {
    Signer(SigningKey::hmac(Algorithm::HS256, secret())).signJson(Claims(), "[]");
  });
}

void
testJwks() {
  std::vector<SigningKey> keys = {
    SigningKey::asymmetric(Algorithm::PS256, PrivateKey<>::generate(KeyType::RSA, 2048), "rsa"),
    SigningKey::asymmetric(Algorithm::ES256, PrivateKey<>::generate(KeyType::P256), "p256"),
    SigningKey::asymmetric(Algorithm::ES512, PrivateKey<>::generate(KeyType::P521), "p521"),
    SigningKey::asymmetric(Algorithm::EDDSA, PrivateKey<>::generate(KeyType::ED25519), "ed"),
  };
  std::vector<VerificationKey> published;
  for(const SigningKey& key : keys) {
    published.push_back(key.verificationKey());
  }
  // Keys read from the published set verify the tokens of the signing keys
  std::vector<VerificationKey> read = anch::jwt::readJwks(anch::jwt::writeJwks(published));
  anch::ut::assertThat(read.size() == keys.size(), "JWK set size {}", read.size());
  Verifier verifier(read);
  for(const SigningKey& key : keys) {
    anch::jwt::Jwt<> jwt = verifier.verify(Signer(key).sign(validClaims()));
    anch::ut::assertThat(jwt.header.keyId == key.getId(), "JWK set key {}", key.getId().value_or(""));
  }
  // Unsupported or unusable keys of a set are ignored
  std::string set = R"({"keys":[)"
    R"({"kty":"RSA","use":"enc","n":"AQAB","e":"AQAB"},)"
    R"({"kty":"EC","crv":"secp256k1","x":"AA","y":"AA"},)"
    R"({"kty":"RSA","alg":"RSA-OAEP","n":"AQAB","e":"AQAB"},)"
    R"({"kty":"OKP","crv":"X25519","x":"AA"},)"
    R"({"kty":"EC","crv":"P-256","x":"!!","y":"AA"},)"
    R"({"kty":"oct","k":"c2VjcmV0"},)"
    R"({"kty":"unknown"},)";
  set += std::string_view(anch::jwt::writeJwks({published[3]})).substr(9);
  std::vector<VerificationKey> filtered = anch::jwt::readJwks(set);
  anch::ut::assertThat(filtered.size() == 1 && filtered.front().getAlgorithm() == Algorithm::EDDSA,
		       "filtered JWK set: {} keys", filtered.size());
  // Single keys
  const std::string one = anch::jwt::writeJwks({published[1]});
  VerificationKey ec = anch::jwt::readJwk(std::string_view(one).substr(9, one.size() - 11));
  anch::ut::assertThat(ec.getAlgorithm() == Algorithm::ES256 && ec.getId() == "p256", "single JWK");
  checkInvalid("JWK for encryption", []() { anch::jwt::readJwk(R"({"kty":"oct","use":"enc","k":"AAAA"})"); });
  checkInvalid("unknown JWK type", []() { anch::jwt::readJwk(R"({"kty":"unknown"})"); });
  checkInvalid("JWK without x", []() { anch::jwt::readJwk(R"({"kty":"OKP","crv":"Ed25519"})"); });
  checkInvalid("JWK not JSON", []() { anch::jwt::readJwk("kty"); });
  checkInvalid("HMAC secret published", []() {
    anch::jwt::writeJwks({VerificationKey::hmac(Algorithm::HS256, secret())});
  });
}
// Tests -


void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH JWT unit tests")
    .description("Test JSON Web Tokens verification and signing")
    .add("algorithms", testAlgorithms)
    .add("rfc7515", testRfc7515)
    .add("openssl-tokens", testOpensslTokens)
    .add("round-trip", testRoundTrip)
    .add("refused", testRefused)
    .add("dates", testDates)
    .add("issuer-audience", testIssuerAudience)
    .add("keys", testKeys)
    .add("jwks", testJwks)
    ;
}

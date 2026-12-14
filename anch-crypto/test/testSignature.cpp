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
#include "crypto/bytes.hpp"
#include "crypto/keys.hpp"
#include "crypto/signature.hpp"

#include <format>
#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::crypto::Ecdsa;
using anch::crypto::Ed25519;
using anch::crypto::KeyType;
using anch::crypto::P256;
using anch::crypto::P384;
using anch::crypto::P521;
using anch::crypto::RsaPkcs1;
using anch::crypto::RsaPss;
using anch::crypto::Sha256;
using anch::crypto::Sha384;
using anch::crypto::Sha512;
using anch::crypto::asBytes;
using anch::crypto::toHex;

/*! Public key of the default backend */
using PublicKey = anch::crypto::PublicKey<>;
/*! Private key of the default backend */
using PrivateKey = anch::crypto::PrivateKey<>;


// Vectors +
namespace {

  /*! Signed data (vectors produced with the openssl command) */
  const std::string_view MESSAGE = "eyJhbGciOiJSUzI1NiJ9.eyJzdWIiOiJhbmNoIn0";

  const std::string_view RSA_PUBLIC =
    "-----BEGIN PUBLIC KEY-----\n"
    "MIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEAkZN6RwUSP0oosrEoKT29\n"
    "XA1EjKfa8Juh66XvPhkIKacFEpjf1AhhkJsxVLePWsxxTfZW/WbGpGFg7zaS9tZH\n"
    "NL0jH6y+h1aP0sFJtrDEE1B7BBqSDDNMYvf8emCBN08gJkL9JUZhWblpd9KyHHdu\n"
    "QamIqkjTSxQoyNzbaEr/gFDu0gPbd0CCLYupOVBsmctZGQeGYDo1StOoApub9B8U\n"
    "ovcPzloB3HkUy5SdWgsakvyDPRZtRn13MRo92w1OZlA+fNjx2NTXmq/26C4TT+xv\n"
    "WdiFPeABhewb2V5gtjCle9PxkAvuOOTDRjcSBPBLHBum+Puq/ARm+Lp3F3lxYQgJ\n"
    "EwIDAQAB\n"
    "-----END PUBLIC KEY-----\n";
  const std::string_view P256_PUBLIC =
    "-----BEGIN PUBLIC KEY-----\n"
    "MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEOf6WwZOf54YMuBdIG1KroWAgGfJk\n"
    "x7k284BA7tGGq3LLsiYBuSty7kTt+EM+ODt75u4kZh747Dnc9B6LdR8Smw==\n"
    "-----END PUBLIC KEY-----\n";
  const std::string_view P384_PUBLIC =
    "-----BEGIN PUBLIC KEY-----\n"
    "MHYwEAYHKoZIzj0CAQYFK4EEACIDYgAEUQWl+LvMvTvazCBDsLDSChcYYCn2U8qh\n"
    "blm9eP1hShJ/+eHj6M/jRHzhS7BXXXhs2K7HrZJ0avKk85zs9BKUmefTlRDNOjKI\n"
    "fV4BNGdfi2RWOpQlwSVzcXVwi0JPXQZl\n"
    "-----END PUBLIC KEY-----\n";
  const std::string_view P521_PUBLIC =
    "-----BEGIN PUBLIC KEY-----\n"
    "MIGbMBAGByqGSM49AgEGBSuBBAAjA4GGAAQAFB9Y+V9V8rV3vu0uuPnQ00XrBmKC\n"
    "ZOoomWBVct08CALCV60dfyWQC7yH6j7iyuT8Or0vr2VhHxRZ0W2cXqW2dPcBBCyC\n"
    "hyobP/qaGFKO2tFeTIqwQNZ6vA+0u5w1eWy9qKx9/vlV3lCFkM+PAedkWEoRIBze\n"
    "asRvZLKZXdaoktvBKiA=\n"
    "-----END PUBLIC KEY-----\n";
  const std::string_view P256_PRIVATE =
    "-----BEGIN PRIVATE KEY-----\n"
    "MIGHAgEAMBMGByqGSM49AgEGCCqGSM49AwEHBG0wawIBAQQghrbDDsOep5gPJRrI\n"
    "79bk0Y3nlFpuHZjVzFNVv/XzKh+hRANCAAQ5/pbBk5/nhgy4F0gbUquhYCAZ8mTH\n"
    "uTbzgEDu0YarcsuyJgG5K3LuRO34Qz44O3vm7iRmHvjsOdz0Hot1HxKb\n"
    "-----END PRIVATE KEY-----\n";
  const std::string_view P256_ENCRYPTED =
    "-----BEGIN ENCRYPTED PRIVATE KEY-----\n"
    "MIH0MF8GCSqGSIb3DQEFDTBSMDEGCSqGSIb3DQEFDDAkBBA/69oddxM8q0erb7bV\n"
    "23kHAgIIADAMBggqhkiG9w0CCQUAMB0GCWCGSAFlAwQBKgQQcAFc8BWXXqtYDO1s\n"
    "QfmzRwSBkHbBCgh+Une1ywfALvleazn0xmzX/V3pL/5VImgEwvzGYw4I6yylEiad\n"
    "UrhkuYpLbDH/LS/RAUIeNxFQLC6W4DzlkZY4UvxKB7V007rPBSNi0uwoV9q1PwNh\n"
    "xZ96Hk7tH9Jo0kRoGMuVWvcxi6bPBYsfbSl5/NlA/+LClVyvr2dG9l3a1vsFk0Dr\n"
    "P1zWWFI5ow==\n"
    "-----END ENCRYPTED PRIVATE KEY-----\n";
  const std::string_view RS256_SIGNATURE =
    "04ddb3c117987555d0a728594ab5d052b1c57b892557589eb17be9a5b854948d4d5b4e049e65d27e4ed71ef34184de83"
    "1af9e0447c559d4cd056ad791f8ff9fda0aff479dc713df5f25dd54171b03d33a274ee10be43f22594aea9ffd8a7d9c0"
    "430a3f6edabad96b01ab09f4690b006153e9ad132710f4162447f823f6d32548ba1fd653e9874549ff19c6a855a7b461"
    "d6084103f390e525dc632aa9325a542742b2a4452023460df572a2d1045303edc3ed1aa9d60216f8b5b55a14dd4da074"
    "195884e9fcf23122dc5c80159f5f655913286a9d721024715fdc41e826aa8f1b9aaf75bd07959c155462af15d97667bc"
    "b75a22077e2be4ca25483842cc7f4c0b";
  const std::string_view PS256_SIGNATURE =
    "86ca377f4b879ad06ccb680830e8097d3d45a3169bb813c8bda61a6e35d09a6bbf49f29402e824876135fb645c0dd49a"
    "6bdbd82ee8102fabe1de9414dd07496315d1c7fa3b0f00e5c2828151b436e69ac44538ce11ba774f7340770a5b873cc9"
    "ea13b968c45bea89d3bb6e5aa966c4d43ace85938feb0f91cd80003d8a5f17eb47c8d76ce645050d128875d5e8cb214b"
    "b4226c0ef202edadeb752089b15231b37f75d7e7fdae172788d46ca344d73a8b1dbafd76c0978ec80c1c6f8f9a3888d6"
    "2e3f88486b67cd7eabbd96888e55e441a19626135599c4245fdca217fe0049f010f902567804a7ddf582791ec3bfef39"
    "6d8ffc493f2024b223b79a8677e1b26a";
  const std::string_view ES256_SIGNATURE =
    "46c8e308dca55390e477bcc4cc854c4a4bea40e208dff0d159beb9e8f3bde404903489b601a7848dfca4cef769ddc887"
    "101f64b9e18df671fac5ea619df0d5d4";
  const std::string_view ES384_SIGNATURE =
    "8d32c10e9fb04050bf87043ea7cebc46c8864821394564a14638e59ce4aaf36eab458450f4ca46fb8c2452d343246719"
    "3afb5a12d2bc4e470c83611f5d4feda2b3fd7e434989b93e53d80da63090cd2991e5b116df0512390c9a2c35270d9bf5";
  const std::string_view ES512_SIGNATURE =
    "012901570260bfbe617a9d3a0f3f6a146a23027640ee3334b5223834c9a3c8cfc0fccde25df4490e3cf7b3cba60e451e"
    "77cd36958e62ad95ab8ff729fc9107c6074e01e119f0d781fe069df132b2825423cddc27c2a24934bbc5a49769180fb3"
    "df4fd55e2238282071cc5f34b3a4978b1f20f1753ecf879ec9125566b939ac418969889d";
  const std::string_view RSA_PUBLIC_DER =
    "30820122300d06092a864886f70d01010105000382010f003082010a028201010091937a4705123f4a28b2b128293dbd"
    "5c0d448ca7daf09ba1eba5ef3e190829a7051298dfd40861909b3154b78f5acc714df656fd66c6a46160ef3692f6d647"
    "34bd231facbe87568fd2c149b6b0c413507b041a920c334c62f7fc7a6081374f202642fd25466159b96977d2b21c776e"
    "41a988aa48d34b1428c8dcdb684aff8050eed203db7740822d8ba939506c99cb59190786603a354ad3a8029b9bf41f14"
    "a2f70fce5a01dc7914cb949d5a0b1a92fc833d166d467d77311a3ddb0d4e66503e7cd8f1d8d4d79aaff6e82e134fec6f"
    "59d8853de00185ec1bd95e60b630a57bd3f1900bee38e4c346371204f04b1c1ba6f8fbaafc0466f8ba77177971610809"
    "130203010001";
  const std::string_view RSA_MODULUS =
    "91937a4705123f4a28b2b128293dbd5c0d448ca7daf09ba1eba5ef3e190829a7051298dfd40861909b3154b78f5acc71"
    "4df656fd66c6a46160ef3692f6d64734bd231facbe87568fd2c149b6b0c413507b041a920c334c62f7fc7a6081374f20"
    "2642fd25466159b96977d2b21c776e41a988aa48d34b1428c8dcdb684aff8050eed203db7740822d8ba939506c99cb59"
    "190786603a354ad3a8029b9bf41f14a2f70fce5a01dc7914cb949d5a0b1a92fc833d166d467d77311a3ddb0d4e66503e"
    "7cd8f1d8d4d79aaff6e82e134fec6f59d8853de00185ec1bd95e60b630a57bd3f1900bee38e4c346371204f04b1c1ba6"
    "f8fbaafc0466f8ba7717797161080913";
  const std::string_view RSA_EXPONENT =
    "010001";
  const std::string_view P256_X =
    "39fe96c1939fe7860cb817481b52aba1602019f264c7b936f38040eed186ab72";
  const std::string_view P256_Y =
    "cbb22601b92b72ee44edf8433e383b7be6ee24661ef8ec39dcf41e8b751f129b";
  const std::string_view P521_X =
    "00141f58f95f55f2b577beed2eb8f9d0d345eb06628264ea2899605572dd3c0802c257ad1d7f25900bbc87ea3ee2cae4"
    "fc3abd2faf65611f1459d16d9c5ea5b674f7";
  const std::string_view P521_Y =
    "01042c82872a1b3ffa9a18528edad15e4c8ab040d67abc0fb4bb9c35796cbda8ac7dfef955de508590cf8f01e764584a"
    "11201cde6ac46f64b2995dd6a892dbc12a20";

  /*! RFC 8032 section 7.1 test 1: private key (seed) */
  const std::string_view ED25519_SEED = "9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60";

  /*! RFC 8032 section 7.1 test 1: public key */
  const std::string_view ED25519_PUBLIC = "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a";

  /*! RFC 8032 section 7.1 test 1: signature of the empty message */
  const std::string_view ED25519_SIGNATURE =
    "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46b"
    "d25bf5f0595bbe24655141438e7a100b";

  /*! PKCS#8 DER prefix of an Ed25519 private key (RFC 8410), followed by the 32 bytes of the seed */
  const std::string_view ED25519_PKCS8_PREFIX = "302e020100300506032b657004220420";

}
// Vectors -


// Helpers +
/*!
 * Bytes of an hexadecimal text
 *
 * \param hex the hexadecimal text
 *
 * \return the bytes
 */
std::vector<std::byte>
fromHex(std::string_view hex) {
  std::vector<std::byte> bytes;
  for(std::size_t i = 0 ; i + 1 < hex.size() ; i += 2) {
    bytes.push_back(static_cast<std::byte>(std::stoul(std::string(hex.substr(i, 2)), nullptr, 16)));
  }
  return bytes;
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
 * Check a signature of the message, the message modified and the signature modified
 *
 * \tparam A the algorithm
 *
 * \param what the checked signature
 * \param key the public key
 * \param signature the signature
 */
template<typename A>
void
checkSignature(std::string_view what, const PublicKey& key, std::vector<std::byte> signature) {
  using Signature = anch::crypto::Signature<A>;
  anch::ut::assertThat(Signature::verify(key, MESSAGE, signature), "{}: valid signature refused", what);
  std::string modified(MESSAGE);
  modified.back() = 'x';
  anch::ut::assertThat(!Signature::verify(key, modified, signature), "{}: modified data accepted", what);
  signature[signature.size() / 2] ^= std::byte{0x01};
  anch::ut::assertThat(!Signature::verify(key, MESSAGE, signature), "{}: modified signature accepted", what);
  signature.pop_back();
  anch::ut::assertThat(!Signature::verify(key, MESSAGE, signature), "{}: truncated signature accepted", what);
  anch::ut::assertThat(!Signature::verify(key, MESSAGE, {}), "{}: empty signature accepted", what);
}

/*!
 * Sign with a generated key and verify
 *
 * \tparam A the algorithm
 *
 * \param what the checked algorithm
 * \param type the key type
 */
template<typename A>
void
checkRoundTrip(std::string_view what, KeyType type) {
  PrivateKey key = PrivateKey::generate(type, 2048);
  anch::ut::assertThat(key.type() == type, "{}: generated key type", what);
  std::vector<std::byte> signature = anch::crypto::Signature<A>::sign(key, MESSAGE);
  if constexpr(requires { A::size; }) {
    anch::ut::assertThat(signature.size() == A::size, "{}: signature size {}", what, signature.size());
  }
  checkSignature<A>(what, key.publicKey(), signature);
}
// Helpers -


// Tests +
void
testVerifyOpenssl() {
  checkSignature<RsaPkcs1<Sha256>>("RS256", PublicKey::fromPem(RSA_PUBLIC), fromHex(RS256_SIGNATURE));
  checkSignature<RsaPss<Sha256>>("PS256", PublicKey::fromPem(RSA_PUBLIC), fromHex(PS256_SIGNATURE));
  checkSignature<Ecdsa<P256, Sha256>>("ES256", PublicKey::fromPem(P256_PUBLIC), fromHex(ES256_SIGNATURE));
  checkSignature<Ecdsa<P384, Sha384>>("ES384", PublicKey::fromPem(P384_PUBLIC), fromHex(ES384_SIGNATURE));
  checkSignature<Ecdsa<P521, Sha512>>("ES512", PublicKey::fromPem(P521_PUBLIC), fromHex(ES512_SIGNATURE));
  // PKCS#1 signature refused by PSS and the other way around
  PublicKey rsa = PublicKey::fromPem(RSA_PUBLIC);
  anch::ut::assertThat(!anch::crypto::Signature<RsaPss<Sha256>>::verify(rsa, MESSAGE, fromHex(RS256_SIGNATURE)),
		       "PKCS#1 signature accepted by PSS");
  anch::ut::assertThat(!anch::crypto::Signature<RsaPkcs1<Sha256>>::verify(rsa, MESSAGE, fromHex(PS256_SIGNATURE)),
		       "PSS signature accepted by PKCS#1");
  anch::ut::assertThat(!anch::crypto::Signature<RsaPkcs1<Sha512>>::verify(rsa, MESSAGE, fromHex(RS256_SIGNATURE)),
		       "SHA-256 signature accepted with SHA-512");
}

void
testEd25519Rfc8032() {
  PrivateKey key = PrivateKey::fromDer(fromHex(std::string(ED25519_PKCS8_PREFIX) + std::string(ED25519_SEED)));
  anch::ut::assertThat(key.type() == KeyType::ED25519, "Ed25519 key type");
  std::string signature = toHex(anch::crypto::Signature<Ed25519>::sign(key, std::string_view()));
  anch::ut::assertThat(signature == ED25519_SIGNATURE, "Ed25519 signature: {}", signature);
  std::string pub = toHex(key.publicKey().ed25519());
  anch::ut::assertThat(pub == ED25519_PUBLIC, "Ed25519 public key: {}", pub);
  PublicKey raw = PublicKey::fromEd25519(fromHex(ED25519_PUBLIC));
  anch::ut::assertThat(anch::crypto::Signature<Ed25519>::verify(raw, std::string_view(), fromHex(ED25519_SIGNATURE)),
		       "Ed25519 signature refused");
  anch::ut::assertThat(!anch::crypto::Signature<Ed25519>::verify(raw, "a", fromHex(ED25519_SIGNATURE)),
		       "Ed25519 signature of other data accepted");
}

void
testRoundTrip() {
  checkRoundTrip<RsaPkcs1<Sha384>>("RS384", KeyType::RSA);
  checkRoundTrip<RsaPss<Sha512>>("PS512", KeyType::RSA);
  checkRoundTrip<Ecdsa<P256, Sha256>>("ES256", KeyType::P256);
  checkRoundTrip<Ecdsa<P384, Sha384>>("ES384", KeyType::P384);
  checkRoundTrip<Ecdsa<P521, Sha512>>("ES512", KeyType::P521);
  checkRoundTrip<Ed25519>("EdDSA", KeyType::ED25519);
}

void
testWrongKeyType() {
  PrivateKey ec = PrivateKey::generate(KeyType::P256);
  checkInvalid("RSA algorithm with EC key", [&]() { anch::crypto::Signature<RsaPkcs1<Sha256>>::sign(ec, MESSAGE); });
  checkInvalid("P-384 algorithm with P-256 key", [&]() {
    anch::crypto::Signature<Ecdsa<P384, Sha384>>::verify(ec.publicKey(), MESSAGE, {});
  });
  checkInvalid("Ed25519 algorithm with EC key", [&]() { anch::crypto::Signature<Ed25519>::sign(ec, MESSAGE); });
  checkInvalid("small RSA key generation", []() { PrivateKey::generate(KeyType::RSA, 1024); });
}

void
testPemDer() {
  PublicKey key = PublicKey::fromPem(RSA_PUBLIC);
  anch::ut::assertThat(key.type() == KeyType::RSA && key.bits() == 2048, "RSA key type and size");
  anch::ut::assertThat(key.toPem() == RSA_PUBLIC, "RSA PEM round trip: {}", key.toPem());
  anch::ut::assertThat(toHex(key.toDer()) == RSA_PUBLIC_DER, "RSA DER");
  anch::ut::assertThat(PublicKey::fromDer(fromHex(RSA_PUBLIC_DER)).toPem() == RSA_PUBLIC, "RSA DER round trip");
  anch::ut::assertThat(PublicKey::fromPem(P384_PUBLIC).type() == KeyType::P384, "P-384 key type");
  // Private keys
  PrivateKey priv = PrivateKey::fromPem(P256_PRIVATE);
  anch::ut::assertThat(priv.type() == KeyType::P256 && priv.bits() == 256, "P-256 key type and size");
  anch::ut::assertThat(priv.publicKey().toPem() == P256_PUBLIC, "P-256 public key of private key");
  PrivateKey copy = PrivateKey::fromPem(priv.toPem());
  checkSignature<Ecdsa<P256, Sha256>>("PEM round trip", PublicKey::fromPem(P256_PUBLIC),
				      anch::crypto::Signature<Ecdsa<P256, Sha256>>::sign(copy, MESSAGE));
  PrivateKey decrypted = PrivateKey::fromPem(P256_ENCRYPTED, "anch-secret");
  anch::ut::assertThat(decrypted.publicKey().toPem() == P256_PUBLIC, "encrypted private key");
  checkInvalid("encrypted key without password", []() { PrivateKey::fromPem(P256_ENCRYPTED); });
  checkInvalid("encrypted key with wrong password", []() { PrivateKey::fromPem(P256_ENCRYPTED, "wrong"); });
  // Invalid keys
  checkInvalid("public PEM as private key", []() { PrivateKey::fromPem(P256_PUBLIC); });
  checkInvalid("private PEM as public key", []() { PublicKey::fromPem(P256_PRIVATE); });
  checkInvalid("not PEM", []() { PublicKey::fromPem("not a key"); });
  checkInvalid("truncated DER", []() {
    std::vector<std::byte> der = fromHex(RSA_PUBLIC_DER);
    der.pop_back();
    PublicKey::fromDer(der);
  });
  checkInvalid("DER with trailing bytes", []() {
    std::vector<std::byte> der = fromHex(RSA_PUBLIC_DER);
    der.push_back(std::byte{0});
    PublicKey::fromDer(der);
  });
}

void
testComponents() {
  PublicKey rsa = PublicKey::fromRsa(fromHex(RSA_MODULUS), fromHex(RSA_EXPONENT));
  anch::ut::assertThat(rsa.toPem() == RSA_PUBLIC, "RSA key of components");
  anch::ut::assertThat(toHex(rsa.rsaModulus()) == RSA_MODULUS && toHex(rsa.rsaExponent()) == RSA_EXPONENT,
		       "RSA components");
  PublicKey p256 = PublicKey::fromEc(KeyType::P256, fromHex(P256_X), fromHex(P256_Y));
  anch::ut::assertThat(p256.toPem() == P256_PUBLIC, "P-256 key of coordinates");
  PublicKey p521 = PublicKey::fromEc(KeyType::P521, fromHex(P521_X), fromHex(P521_Y));
  anch::ut::assertThat(p521.toPem() == P521_PUBLIC, "P-521 key of coordinates");
  anch::ut::assertThat(toHex(p521.ecX()) == P521_X && toHex(p521.ecY()) == P521_Y, "P-521 coordinates (66 bytes)");
  PublicKey ed = PrivateKey::generate(KeyType::ED25519).publicKey();
  anch::ut::assertThat(PublicKey::fromEd25519(ed.ed25519()).toPem() == ed.toPem(), "Ed25519 key bytes");
  // Invalid components
  checkInvalid("point not on the curve", []() {
    std::vector<std::byte> y = fromHex(P256_Y);
    y.back() ^= std::byte{0x01};
    PublicKey::fromEc(KeyType::P256, fromHex(P256_X), y);
  });
  checkInvalid("short coordinate", []() {
    PublicKey::fromEc(KeyType::P256, fromHex(P256_X.substr(2)), fromHex(P256_Y));
  });
  checkInvalid("RSA is not a curve", []() { PublicKey::fromEc(KeyType::RSA, fromHex(P256_X), fromHex(P256_Y)); });
  checkInvalid("empty RSA modulus", []() { PublicKey::fromRsa({}, fromHex(RSA_EXPONENT)); });
  checkInvalid("even RSA modulus", []() {
    std::vector<std::byte> modulus = fromHex(RSA_MODULUS);
    modulus.back() &= std::byte{0xfe};
    PublicKey::fromRsa(modulus, fromHex(RSA_EXPONENT));
  });
  checkInvalid("Ed25519 key of 31 bytes", []() { PublicKey::fromEd25519(std::vector<std::byte>(31)); });
  checkInvalid("RSA components of EC key", [&]() { p256.rsaModulus(); });
  checkInvalid("EC coordinates of RSA key", [&]() { rsa.ecX(); });
  checkInvalid("Ed25519 bytes of RSA key", [&]() { rsa.ed25519(); });
}

void
testCopy() {
  PrivateKey key = PrivateKey::generate(KeyType::ED25519);
  PrivateKey copy = key;
  PublicKey pub = key.publicKey();
  {
    PrivateKey moved = std::move(key);
    key = moved;
  }
  std::vector<std::byte> signature = anch::crypto::Signature<Ed25519>::sign(copy, MESSAGE);
  anch::ut::assertThat(anch::crypto::Signature<Ed25519>::verify(pub, MESSAGE, signature), "copied key");
  signature = anch::crypto::Signature<Ed25519>::sign(key, MESSAGE);
  anch::ut::assertThat(anch::crypto::Signature<Ed25519>::verify(pub, MESSAGE, signature), "assigned key");
}
// Tests -


void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH crypto signatures unit tests")
    .description("Test asymmetric keys and signatures (OpenSSL backend)")
    .add("verify-openssl", testVerifyOpenssl)
    .add("ed25519-rfc8032", testEd25519Rfc8032)
    .add("round-trip", testRoundTrip)
    .add("wrong-key-type", testWrongKeyType)
    .add("pem-der", testPemDer)
    .add("components", testComponents)
    .add("copy", testCopy)
    ;
}

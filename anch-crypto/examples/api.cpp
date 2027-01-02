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
//! [includes]
#include "crypto/aead.hpp"
#include "crypto/bytes.hpp"
#include "crypto/digest.hpp"
#include "crypto/kdf.hpp"
#include "crypto/keys.hpp"
#include "crypto/keyWrap.hpp"
#include "crypto/mac.hpp"
#include "crypto/secretKey.hpp"
#include "crypto/signature.hpp"
//! [includes]

#include <iostream>
#include <string>
#include <vector>

using anch::crypto::asBytes;
using anch::crypto::toHex;

int
main() {
  //! [digest]
  // One shot
  auto digest = anch::crypto::Digest<anch::crypto::Sha256>::of("abc");
  std::cout << toHex(digest) << std::endl;
  // Several parts: finish returns the digest and starts a new one
  anch::crypto::Digest<anch::crypto::Sha3_256> sha3;
  sha3.update("a").update("bc");
  std::cout << toHex(sha3.finish()) << std::endl;
  //! [digest]

  //! [mac]
  anch::crypto::SecretKey macKey = anch::crypto::SecretKey::generate(32);
  auto code = anch::crypto::Mac<anch::crypto::Hmac<anch::crypto::Sha256>>::of(macKey, "message");
  // Received message and code: verify compares in constant time
  anch::crypto::Mac<anch::crypto::Hmac<anch::crypto::Sha256>> mac(macKey);
  std::cout << std::boolalpha << mac.update("message").verify(code) << std::endl;
  //! [mac]

  //! [aead]
  anch::crypto::SecretKey key = anch::crypto::SecretKey::generate(anch::crypto::Aes256Gcm::keySize);
  anch::crypto::Aead<anch::crypto::Aes256Gcm> aead(key);
  // Sealed message: random nonce, ciphertext and authentication tag ; the associated data are authenticated only
  std::vector<std::byte> sealed = aead.seal(asBytes("secret message"), asBytes("message 42"));
  auto opened = aead.open(sealed, asBytes("message 42"));
  if(opened) {
    std::cout << std::string(reinterpret_cast<const char*>(opened->data()), opened->size()) << std::endl;
  }
  // A modified message (or other associated data) is refused
  sealed.back() ^= std::byte{0x01};
  std::cout << (aead.open(sealed, asBytes("message 42")).error() == anch::crypto::AeadError::AUTHENTICATION)
	    << std::endl;
  //! [aead]

  //! [key-wrap]
  // A data key is stored encrypted with a wrapping key
  anch::crypto::KeyWrap<anch::crypto::Aes256Kw> keyWrap(anch::crypto::SecretKey::generate(32));
  anch::crypto::SecretKey dataKey = anch::crypto::SecretKey::generate(32);
  std::vector<std::byte> wrapped = keyWrap.wrap(dataKey);
  auto unwrapped = keyWrap.unwrap(wrapped);
  std::cout << (unwrapped && *unwrapped == dataKey) << std::endl;
  // A modified value is refused
  wrapped.back() ^= std::byte{0x01};
  std::cout << (keyWrap.unwrap(wrapped).error() == anch::crypto::KeyWrapError::INTEGRITY) << std::endl;
  //! [key-wrap]

  //! [kdf]
  // Independent keys derived from one secret, one per usage
  anch::crypto::SecretKey master = anch::crypto::SecretKey::generate(32);
  anch::crypto::SecretKey encryption = anch::crypto::Kdf<anch::crypto::Hkdf<anch::crypto::Sha256>>::derive(
    master, 32, {}, asBytes("encryption"));
  anch::crypto::SecretKey authentication = anch::crypto::Kdf<anch::crypto::Hkdf<anch::crypto::Sha256>>::derive(
    master, 32, {}, asBytes("authentication"));
  std::cout << (encryption == authentication) << std::endl;
  //! [kdf]

  //! [signature]
  // ECDSA on P-256 with SHA-256 (ES256 of JWS): the private key signs, its public key verifies
  using Es256 = anch::crypto::Ecdsa<anch::crypto::P256, anch::crypto::Sha256>;
  auto privateKey = anch::crypto::PrivateKey<>::generate(anch::crypto::KeyType::P256);
  std::vector<std::byte> signature = anch::crypto::Signature<Es256>::sign(privateKey, "message");
  // The public key is shared in its PEM form ( SubjectPublicKeyInfo ) or as components (JWK)
  auto publicKey = anch::crypto::PublicKey<>::fromPem(privateKey.publicKey().toPem());
  std::cout << anch::crypto::Signature<Es256>::verify(publicKey, "message", signature) << std::endl;
  //! [signature]

  //! [backend]
  // The backend is a template parameter (OpenSSL by default): an algorithm which a backend does not provide is
  // refused at compile time
  auto explicitBackend = anch::crypto::Digest<anch::crypto::Sha512, anch::crypto::OpenSSL>::of("abc");
  std::cout << toHex(explicitBackend) << std::endl;
  //! [backend]
  return 0;
}

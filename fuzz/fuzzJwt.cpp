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
/*
 * JWT verifier fuzzer: any input is refused with anch::jwt::JwtError or accepted ; accepted tokens are tokens signed
 * with the fuzzer key (inputs whose first byte is odd are signed: their header, payload and signature are fuzzed
 * only after the signature has been checked).
 */
#include "jwt/signer.hpp"
#include "jwt/verifier.hpp"

#include <cstdint>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <string>

#include "crypto/secretKey.hpp"

namespace {

  /*! HMAC key of the fuzzer (32 bytes set to 0) */
  const anch::jwt::SigningKey& key() {
    static const anch::jwt::SigningKey instance = anch::jwt::SigningKey::hmac(
      anch::jwt::Algorithm::HS256, std::make_shared<const anch::crypto::SecretKey>(std::size_t{32}), "fuzz");
    return instance;
  }

  /*! Verifier of the fuzzer */
  const anch::jwt::Verifier& verifier() {
    static const anch::jwt::Verifier instance = []() {
      anch::jwt::VerifierOptions options;
      options.requireExpiration = false;
      return anch::jwt::Verifier({key().verificationKey()}, options);
    }();
    return instance;
  }

}

extern "C" int
LLVMFuzzerTestOneInput(const uint8_t* data, std::size_t size) {
  if(size == 0) {
    return 0;
  }
  std::string input(reinterpret_cast<const char*>(data + 1), size - 1);
  if(data[0] % 2 == 1) {
    // Payload signed by the fuzzer: claims and custom claims are read
    try {
      input = anch::jwt::Signer(key()).signJson(anch::jwt::Claims(), input);
    } catch(const std::invalid_argument&) {
      return 0;
    }
  }
  try {
    verifier().check(input);
  } catch(const anch::jwt::JwtError&) {
    // Refused token
  }
  return 0;
}

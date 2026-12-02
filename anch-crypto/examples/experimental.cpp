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
//! [experimental]
#include "crypto/aead.hpp"
#include "crypto/bytes.hpp"
#include "crypto/digest.hpp"
#include "crypto/experimental.hpp" // Library anch::crypto-experimental
#include "crypto/secretKey.hpp"

#include <iostream>

using anch::crypto::Experimental;
using anch::crypto::OpenSSL;

int
main() {
  // The backend is named explicitly: same API, same results
  auto experimental = anch::crypto::Digest<anch::crypto::Sha256, Experimental>::of("abc");
  auto openssl = anch::crypto::Digest<anch::crypto::Sha256, OpenSSL>::of("abc");
  std::cout << anch::crypto::toHex(experimental) << ' ' << std::boolalpha << (experimental == openssl) << std::endl;

  // A message sealed by one backend is opened by the other
  anch::crypto::SecretKey key = anch::crypto::SecretKey::generate(anch::crypto::Aes256Gcm::keySize);
  auto sealed = anch::crypto::Aead<anch::crypto::Aes256Gcm, Experimental>(key).seal(anch::crypto::asBytes("message"));
  std::cout << anch::crypto::Aead<anch::crypto::Aes256Gcm, OpenSSL>(key).open(sealed).has_value() << std::endl;

  // anch::crypto::Digest<anch::crypto::Sha3_256, Experimental> does not compile: SHA-3 is not provided
  return 0;
}
//! [experimental]

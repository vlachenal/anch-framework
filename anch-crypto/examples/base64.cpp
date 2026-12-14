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
#include "crypto/b2t/base64.hpp"
#include "crypto/b2t/base64url.hpp"
#include "crypto/uuid.hpp"
#include "uuid.hpp"

#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

int
main() {
  //! [base64]
  std::string encoded = anch::crypto::Base64::encode(std::string("AnCH framework"));
  std::cout << encoded << " -> " << anch::crypto::Base64::decode(encoded) << std::endl;
  //! [base64]

  //! [base64url]
  std::string url = anch::crypto::Base64Url::encode(std::string_view("AnCH?"));
  std::cout << url << " -> " << anch::crypto::Base64Url::decodeText(url) << std::endl; // QW5DSD8 -> AnCH?
  try {
    anch::crypto::Base64Url::decode("QW5DSD8="); // padding is refused
  } catch(const std::invalid_argument& error) {
    std::cout << error.what() << std::endl;
  }
  //! [base64url]

  //! [uuid]
  anch::crypto::registerSHA1UUIDProvider(); // version 5 (crypto/uuid.hpp)
  std::cout << anch::UUID::generateUUID(anch::UUID::Version::SHA1_HASH, anch::UUID::namespaceDNS(), "www.example.com")
	    << std::endl;
  //! [uuid]
  return 0;
}

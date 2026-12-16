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
#pragma once

#include "anch-rest-oauth2-export.hpp"

#include <string>
#include <string_view>

namespace anch::rest::oauth2 {

  /*!
   * Random text for \c state , \c nonce , codes and tokens
   *
   * \return 256 random bits in base64url (43 characters)
   *
   * \throw anch::crypto::CryptoError the random generator failed
   *
   * \since 0.5
   */
  ANCH_REST_OAUTH2_EXPORT std::string randomText();

  /*!
   * Code challenge \c S256 of a code verifier (PKCE, RFC 7636). The verifier is a \ref randomText kept by the client
   * until the code is exchanged.
   *
   * \param verifier the code verifier
   *
   * \return the code challenge ( \c code_challenge of the authorization request, with \c code_challenge_method=S256 )
   *
   * \since 0.5
   */
  ANCH_REST_OAUTH2_EXPORT std::string codeChallenge(std::string_view verifier);

}  // anch::rest::oauth2

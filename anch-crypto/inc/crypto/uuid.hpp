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
#pragma once

#include "anch-crypto-export.hpp"


namespace anch::crypto {

  /*!
   * \brief Register the name based UUID provider of version 3 (MD5, RFC 9562)
   *
   * The digest is computed with the default backend (OpenSSL).
   *
   * \author Vincent Lachenal
   *
   * \since 0.1
   */
  ANCH_CRYPTO_EXPORT void registerMD5UUIDProvider();

  /*!
   * \brief Register the name based UUID provider of version 5 (SHA-1, RFC 9562)
   *
   * The digest is computed with the default backend (OpenSSL).
   *
   * \author Vincent Lachenal
   *
   * \since 0.1
   */
  ANCH_CRYPTO_EXPORT void registerSHA1UUIDProvider();

}  // anch::crypto

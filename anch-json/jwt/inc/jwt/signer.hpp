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

#include "anch-json-jwt-export.hpp"

#include <string>
#include <string_view>

#include "jwt/claims.hpp"
#include "jwt/keys.hpp"


namespace anch::jwt {

  /*!
   * \brief JWT issuer: JWS compact serialization signed with its key
   *
   * The header has the algorithm and the identifier ( \c kid ) of the key, and \c typ \c JWT . A signer can be used by
   * several threads.
   * \snippet{trimleft} anch-json/jwt/examples/jwt.cpp sign
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_JSON_JWT_EXPORT Signer {

    // Attributes +
  private:
    /*! Key */
    anch::jwt::SigningKey _key;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Signer constructor
     *
     * \param key the key
     */
    explicit Signer(anch::jwt::SigningKey key);
    // Constructors -

    // Methods +
  public:
    /*!
     * Sign claims
     *
     * \tparam T the custom claims (described by an \c anch::Mapping specialization): their field names must not be
     *         the names of the registered claims
     *
     * \param claims the registered claims (empty claims are not written)
     * \param custom the custom claims
     *
     * \return the token
     *
     * \throw anch::json::MappingError custom claims which can not be written (constraints)
     * \throw anch::crypto::CryptoError the backend failed
     */
    template<typename T = anch::jwt::Empty>
    std::string sign(const anch::jwt::Claims& claims, const T& custom = T()) const;

    /*!
     * Sign claims of which custom claims are already written in JSON
     *
     * \param claims the registered claims
     * \param custom the custom claims JSON object ( \c {} for none)
     *
     * \return the token
     *
     * \throw std::invalid_argument custom claims are not a JSON object
     * \throw anch::crypto::CryptoError the backend failed
     */
    std::string signJson(const anch::jwt::Claims& claims, std::string_view custom) const;
    // Methods -

  };

}  // anch::jwt

#include "jwt/impl/signer.hpp"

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

#include <string>

#include "jwt/verifier.hpp"
#include "rest/oauth2/tokenClient.hpp"

namespace anch::rest::oidc {

  /*!
   * \brief User authenticated by the provider
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct Identity {

    // Attributes +
    /*! User identifier ( \c sub ): unique and never reused for this issuer, unlike the name or the e-mail */
    std::string subject = {};

    /*! Verified ID token: registered claims and JSON payload */
    anch::jwt::Verified idToken = {};

    /*! Tokens: the access token is not verified (it is for the API which accepts it) */
    anch::rest::oauth2::TokenResponse tokens = {};

    /*! Path of the application to open */
    std::string returnTo = {};
    // Attributes -

    // Methods +
    /*!
     * Read claims of the ID token ( \c name , \c email , roles, ...)
     * \snippet{trimleft} anch-rest/examples/oidc/oidcLogin.cpp claims
     *
     * \tparam T the claims, described by an \c anch::Mapping specialization (other claims are ignored)
     *
     * \return the claims
     *
     * \throw anch::json::MappingError claim of another type
     */
    template<typename T>
    T claims() const;
    // Methods -

  };

}  // anch::rest::oidc

#include "rest/oidc/impl/identity.hpp"

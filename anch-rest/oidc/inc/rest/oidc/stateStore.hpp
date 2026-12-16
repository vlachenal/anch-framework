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

#include "anch-rest-oidc-export.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "crypto/secretKey.hpp"
#include "mapping.hpp"

namespace anch::rest::oidc {

  /*!
   * \brief Login in progress: what has to be found again when the user comes back from the provider
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct LoginState {
    /*! \c state of the authorization request */
    std::string state = {};

    /*! \c nonce of the ID token */
    std::string nonce = {};

    /*! PKCE code verifier: secret */
    std::string codeVerifier = {};

    /*! Issuer of the provider */
    std::string issuer = {};

    /*! Client identifier */
    std::string client = {};

    /*! Path to open after the login */
    std::string returnTo = {};

    /*! Expiration, in seconds since 1970-01-01T00:00:00Z */
    std::int64_t expiration = 0;
  };

}  // anch::rest::oidc

/*!
 * \brief \ref anch::rest::oidc::LoginState mapping
 *
 * \since 0.5
 */
template<>
struct anch::Mapping<anch::rest::oidc::LoginState> {
  /*!
   * Register fields
   *
   * \param mapper the mapper
   */
  static void
  registerObject(anch::ObjectMapper<anch::rest::oidc::LoginState> auto& mapper) {
    mapper
      .registerField("state", &anch::rest::oidc::LoginState::state)
      .registerField("nonce", &anch::rest::oidc::LoginState::nonce)
      .registerField("verifier", &anch::rest::oidc::LoginState::codeVerifier)
      .registerField("issuer", &anch::rest::oidc::LoginState::issuer)
      .registerField("client", &anch::rest::oidc::LoginState::client)
      .registerField("returnTo", &anch::rest::oidc::LoginState::returnTo)
      .registerField("expiration", &anch::rest::oidc::LoginState::expiration);
  }
};

namespace anch::rest::oidc {

  /*!
   * \brief Store of the logins in progress
   *
   * \ref OidcLogin always keeps a cookie in the browser, so that a login is finished by the browser which started it.
   * The store chooses the value of this cookie: the encrypted login ( \ref SealedStateStore ), or the random key of a
   * login kept in a database or a cache shared by the processes of the application. The second one refuses a login used
   * twice: \ref take has to read and remove it in one atomic operation.\n
   * Stores are called by several threads.
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_REST_OIDC_EXPORT LoginStateStore {

    // Constructors +
  public:
    /*!
     * \ref LoginStateStore default constructor
     */
    LoginStateStore() = default;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref LoginStateStore destructor
     */
    virtual ~LoginStateStore();
    // Destructor -

    // Methods +
  public:
    /*!
     * Save a login
     *
     * \param login the login
     *
     * \return the cookie value (see \ref anch::rest::SetCookie ): it can not be guessed, and does not reveal the login
     */
    virtual std::string save(const anch::rest::oidc::LoginState& login) const = 0;

    /*!
     * Find a login. \ref OidcLogin checks its content, expiration included.
     *
     * \param value the cookie value: it comes from the browser, it can be anything
     *
     * \return the login, empty when it is unknown
     */
    virtual std::optional<anch::rest::oidc::LoginState> take(std::string_view value) const = 0;
    // Methods -

  };

  /*!
   * \brief Logins kept by the browser: the cookie is the encrypted and authenticated login (AES-256-GCM)
   *
   * Nothing is kept by the application: the processes which have the same key finish the logins of each other. The
   * consequence is that a copy of the cookie is accepted until the login expires, even when the browser has removed it:
   * the code, accepted once by the provider, protects against a second login.
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_REST_OIDC_EXPORT SealedStateStore: public anch::rest::oidc::LoginStateStore {

    // Attributes +
  private:
    /*! Encryption key */
    anch::crypto::SecretKey _key;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref SealedStateStore constructor
     *
     * \param key the key (32 random bytes), the same one in every process of the application
     *
     * \throw std::invalid_argument wrong key size
     */
    explicit SealedStateStore(anch::crypto::SecretKey key);
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref SealedStateStore destructor
     */
    virtual ~SealedStateStore() override;
    // Destructor -

    // Methods +
  public:
    /*!
     * Encrypt a login
     *
     * \param login the login
     *
     * \return the encrypted login in base64url
     */
    virtual std::string save(const anch::rest::oidc::LoginState& login) const override;

    /*!
     * Decrypt a login
     *
     * \param value the cookie value
     *
     * \return the login, empty when the value was not encrypted with this key or has been modified
     */
    virtual std::optional<anch::rest::oidc::LoginState> take(std::string_view value) const override;
    // Methods -

  };

}  // anch::rest::oidc

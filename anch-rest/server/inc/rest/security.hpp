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

#include "anch-rest-server-export.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "rest/request.hpp"
#include "rest/securityContext.hpp"

namespace anch::rest {

  /*!
   * \brief Access rule of a route
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  enum class Access {
    /*! No authentication required (anonymous or authenticated callers) */
    ANONYMOUS,

    /*! Authenticated callers only: \c 401 for anonymous callers */
    AUTHENTICATED
  };

  /*!
   * \brief Authentication scheme: checks the credentials of the \c Authorization header
   *
   * One authenticator by scheme. \ref credentials reads the credentials of the request (by default: \c Authorization
   * header of the scheme), \ref authenticate checks them. Authenticators are shared by the threads of the server:
   * they are called concurrently. It can throw \ref HttpException to give the response ( \c 401 with its \c WWW-Authenticate
   * header, \c 403 ).
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_REST_SERVER_EXPORT Authenticator {

    // Constructors +
  public:
    /*!
     * \ref Authenticator default constructor
     */
    Authenticator() = default;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref Authenticator destructor
     */
    virtual ~Authenticator();
    // Destructor -

    // Methods +
  public:
    /*!
     * Authentication scheme: scheme of the \c Authorization header (compared case insensitively), name of the scheme
     * for others (route rule \c .schemes() , \ref Principal::scheme )
     *
     * \return the scheme
     */
    virtual std::string_view scheme() const noexcept = 0;

    /*!
     * Read the credentials of a request: by default, the credentials of the \c Authorization header when its scheme is
     * \ref scheme (spaces after the scheme are skipped)
     *
     * \param request the request
     *
     * \return the credentials, \c std::nullopt when the request has none for this scheme
     *
     * \since 0.5
     */
    virtual std::optional<std::string> credentials(const anch::rest::Request& request) const;

    /*!
     * Authenticate credentials
     *
     * \param credentials the credentials of the request ( \ref credentials )
     *
     * \return the principal, \c std::nullopt for refused credentials ( \c 401 with \ref rejection )
     */
    virtual std::optional<anch::rest::Principal> authenticate(std::string_view credentials) const = 0;

    /*!
     * \c WWW-Authenticate value of \c 401 responses to anonymous callers
     *
     * \return the challenge
     */
    virtual std::string challenge() const = 0;

    /*!
     * \c WWW-Authenticate value of \c 401 responses to refused credentials (by default: \ref challenge )
     *
     * \return the challenge
     */
    virtual std::string rejection() const;
    // Methods -

  };

  /*!
   * Basic credentials check: principal of user and password, \c std::nullopt for refused credentials
   *
   * \since 0.5
   */
  using BasicCheck = std::function<std::optional<anch::rest::Principal>(std::string_view user,
									std::string_view password)>;

  /*!
   * \brief Basic authentication (RFC 7617)
   *
   * User and password are sent in clear text (base64) with each request: use it over TLS only. Passwords are checked
   * by the application: store salted and slow hashes (Argon2, scrypt, PBKDF2) and compare them in constant time.
   * Decoded credentials are erased from memory after the check.
   * \snippet{trimleft} anch-rest/examples/security.cpp basic
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_REST_SERVER_EXPORT BasicAuthenticator: public anch::rest::Authenticator {

    // Attributes +
  private:
    /*! Challenge */
    std::string _challenge;

    /*! Credentials check */
    anch::rest::BasicCheck _check;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref BasicAuthenticator constructor
     *
     * \param realm the protection space name
     * \param check the credentials check
     *
     * \throw std::invalid_argument invalid realm (control characters) or empty check
     */
    BasicAuthenticator(std::string_view realm, anch::rest::BasicCheck check);
    // Constructors -

    // Methods +
  public:
    /*!
     * \c Basic scheme
     *
     * \return \c Basic
     */
    virtual std::string_view scheme() const noexcept override;

    /*!
     * Decode credentials (base64 of \c user:password ) and check them
     *
     * \param credentials the credentials
     *
     * \return the principal (scheme \c Basic ), \c std::nullopt for invalid or refused credentials
     */
    virtual std::optional<anch::rest::Principal> authenticate(std::string_view credentials) const override;

    /*!
     * Challenge: \c Basic \c realm="...", \c charset="UTF-8"
     *
     * \return the challenge
     */
    virtual std::string challenge() const override;
    // Methods -

  };

  /*!
   * Bearer token check: principal of token, \c std::nullopt for refused token
   *
   * \since 0.5
   */
  using BearerCheck = std::function<std::optional<anch::rest::Principal>(std::string_view token)>;

  /*!
   * \brief Bearer token authentication (RFC 6750)
   *
   * The token is checked by the application (or by \c anch::rest::JwtAuthenticator of anch-rest-jwt for JSON Web
   * Tokens).
   * \snippet{trimleft} anch-rest/examples/security.cpp bearer
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_REST_SERVER_EXPORT BearerAuthenticator: public anch::rest::Authenticator {

    // Attributes +
  private:
    /*! Realm parameter */
    std::string _realm;

    /*! Token check */
    anch::rest::BearerCheck _check;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref BearerAuthenticator constructor
     *
     * \param realm the protection space name
     * \param check the token check
     *
     * \throw std::invalid_argument invalid realm (control characters) or empty check
     */
    BearerAuthenticator(std::string_view realm, anch::rest::BearerCheck check);
    // Constructors -

    // Methods +
  public:
    /*!
     * \c Bearer scheme
     *
     * \return \c Bearer
     */
    virtual std::string_view scheme() const noexcept override;

    /*!
     * Check token syntax (RFC 6750 \c b64token ) and check token
     *
     * \param credentials the token
     *
     * \return the principal (scheme \c Bearer ), \c std::nullopt for invalid or refused token
     */
    virtual std::optional<anch::rest::Principal> authenticate(std::string_view credentials) const override;

    /*!
     * Challenge: \c Bearer \c realm="..."
     *
     * \return the challenge
     */
    virtual std::string challenge() const override;

    /*!
     * Challenge of refused tokens: \c Bearer \c realm="...", \c error="invalid_token"
     *
     * \return the challenge
     */
    virtual std::string rejection() const override;
    // Methods -

  };

  /*!
   * \brief Location of an API key
   *
   * \since 0.5
   */
  enum class ApiKeyLocation {
    /*! Request header */
    HEADER,

    /*! Query parameter (keys are written in access logs: prefer headers) */
    QUERY,

    /*! Cookie */
    COOKIE
  };

  /*!
   * API key check: principal of key, \c std::nullopt for refused key
   *
   * \since 0.5
   */
  using ApiKeyCheck = std::function<std::optional<anch::rest::Principal>(std::string_view key)>;

  /*!
   * \brief API key authentication (OpenAPI \c apiKey security scheme): key read from a header, a query parameter or a
   * cookie
   *
   * Keys are checked by the application (compare them, or their hashes, in constant time). Refused keys are answered
   * with \c 401 and the challenge \c ApiKey \c name="...", \c in="..." .
   * \snippet{trimleft} anch-rest/examples/security.cpp apikey
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_REST_SERVER_EXPORT ApiKeyAuthenticator: public anch::rest::Authenticator {

    // Attributes +
  private:
    /*! Scheme name */
    std::string _scheme;

    /*! Header, parameter or cookie name */
    std::string _name;

    /*! Key location */
    anch::rest::ApiKeyLocation _location;

    /*! Key check */
    anch::rest::ApiKeyCheck _check;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref ApiKeyAuthenticator constructor
     *
     * \param scheme the scheme name (security scheme name of the OpenAPI document)
     * \param name the header, query parameter or cookie name
     * \param location the key location
     * \param check the key check
     *
     * \throw std::invalid_argument empty scheme or name, invalid name (not a token) or empty check
     */
    ApiKeyAuthenticator(std::string_view scheme, std::string_view name, anch::rest::ApiKeyLocation location,
			anch::rest::ApiKeyCheck check);
    // Constructors -

    // Methods +
  public:
    /*!
     * Scheme name
     *
     * \return the scheme
     */
    virtual std::string_view scheme() const noexcept override;

    /*!
     * Read the key: header (several headers refused: \c 400 ), query parameter or cookie
     *
     * \param request the request
     *
     * \return the key, \c std::nullopt without key
     */
    virtual std::optional<std::string> credentials(const anch::rest::Request& request) const override;

    /*!
     * Check key
     *
     * \param credentials the key
     *
     * \return the principal (scheme of this authenticator), \c std::nullopt for empty or refused key
     */
    virtual std::optional<anch::rest::Principal> authenticate(std::string_view credentials) const override;

    /*!
     * Challenge: \c ApiKey \c name="...", \c in="header" (or \c query , \c cookie )
     *
     * \return the challenge
     */
    virtual std::string challenge() const override;
    // Methods -

  };

  /*!
   * \brief Security of an API ( \ref Api::security )
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct SecurityOptions {
    /*! Authenticators (one by scheme) */
    std::vector<std::shared_ptr<const anch::rest::Authenticator>> authenticators;

    /*! Access of routes without rule ( \c .anonymous() , \c .authenticated() , \c .roles() ): authenticated by
     *  default */
    anch::rest::Access defaultAccess = anch::rest::Access::AUTHENTICATED;
  };

}  // anch::rest


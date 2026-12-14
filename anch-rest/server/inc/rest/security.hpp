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

#include <any>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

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
   * \brief Authenticated caller
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct ANCH_REST_SERVER_EXPORT Principal {
    /*! Name: user of Basic authentication, subject of a JWT, ... */
    std::string name = {};

    /*! Authentication scheme ( \c Basic , \c Bearer , ...) */
    std::string scheme = {};

    /*! Roles (or scopes) */
    std::set<std::string, std::less<>> roles = {};

    /*! Data of the authentication scheme (verified JWT, user of the application, ...), read with
     *  \ref SecurityContext::details */
    std::any details = {};

    /*!
     * Check if principal has a role
     *
     * \param role the role
     *
     * \return \c true when principal has role
     */
    bool hasRole(std::string_view role) const;
  };

  /*!
   * \brief Principal of the current request
   *
   * \ref Api::handle sets the principal of the request in a \c thread_local context for the whole call (filters,
   * endpoint) and clears it at the end: a thread never sees the principal of a previous request. Threads started by
   * an endpoint and bodies written after the end of \ref Api::handle ( \ref Response::stream ) do not see it: give
   * them the principal and open a \ref SecurityContext::Scope .
   * \snippet{trimleft} anch-rest/examples/security.cpp context
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_REST_SERVER_EXPORT SecurityContext {
  public:
    /*!
     * \brief Principal of the current thread while this scope exists: previous principal is restored at its end
     *
     * \author Vincent Lachenal
     *
     * \since 0.5
     */
    class ANCH_REST_SERVER_EXPORT Scope {
      // Attributes +
    private:
      /*! Previous principal */
      const anch::rest::Principal* _previous;
      // Attributes -

      // Constructors +
    public:
      /*!
       * \ref Scope constructor
       *
       * \param principal the principal ( \c nullptr : anonymous ; it has to live as long as this scope)
       */
      explicit Scope(const anch::rest::Principal* principal) noexcept;

      /*!
       * Forbidden \ref Scope copy constructor
       */
      Scope(const Scope&) = delete;
      // Constructors -

      // Destructor +
    public:
      /*!
       * \ref Scope destructor: restore previous principal
       */
      ~Scope() noexcept;
      // Destructor -

      // Methods +
    public:
      /*!
       * Forbidden copy assignment
       */
      Scope& operator=(const Scope&) = delete;
      // Methods -
    };

    // Constructors +
  public:
    /*!
     * \ref SecurityContext private constructor: static functions only
     */
    SecurityContext() = delete;
    // Constructors -

    // Methods +
  public:
    /*!
     * Get the principal of the current thread
     *
     * \return the principal, \c nullptr for anonymous callers
     */
    static const anch::rest::Principal* current() noexcept;

    /*!
     * Get the principal of the current thread
     *
     * \return the principal
     *
     * \throw anch::rest::HttpException \c 401 for anonymous callers
     */
    static const anch::rest::Principal& principal();

    /*!
     * Get the details of the principal of the current thread
     *
     * \tparam T the details type
     *
     * \return the details, \c nullptr for anonymous callers or when details are not a \c T
     */
    template<typename T>
    static const T* details() noexcept;
    // Methods -
  };

  /*!
   * \brief Authentication scheme: checks the credentials of the \c Authorization header
   *
   * One authenticator by scheme. Authenticators are shared by the threads of the server: \ref authenticate is called
   * concurrently. It can throw \ref HttpException to give the response ( \c 401 with its \c WWW-Authenticate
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
     * Authentication scheme, compared case insensitively with the scheme of the \c Authorization header
     *
     * \return the scheme
     */
    virtual std::string_view scheme() const noexcept = 0;

    /*!
     * Authenticate credentials
     *
     * \param credentials the credentials of the \c Authorization header (after the scheme)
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

#include "rest/impl/security.hpp"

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

#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

#include "rest/cookie.hpp"
#include "rest/oauth2/metadata.hpp"
#include "rest/oauth2/tokenClient.hpp"
#include "rest/oidc/error.hpp"
#include "rest/oidc/identity.hpp"
#include "rest/oidc/stateStore.hpp"
#include "rest/request.hpp"
#include "rest/response.hpp"

namespace anch::rest::oidc {

  /*!
   * \brief Options of \ref OidcLogin
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct OidcLoginOptions {
    /*! Issuer identifier of the provider */
    std::string issuer = {};

    /*! Credentials of the application */
    anch::rest::oauth2::ClientCredentials client = {.id = ""};

    /*! URL of the route which finishes the login, as it is registered by the provider: \c https , or \c http on the
     *  loopback interface only (development): the cookie is then not \c Secure */
    std::string redirectUri = {};

    /*! Store of the logins in progress */
    std::shared_ptr<const anch::rest::oidc::LoginStateStore> store = nullptr;

    /*! Requested scopes, separated by spaces: \c openid is required */
    std::string scopes = "openid profile email";

    /*! Additional parameters of the authorization request ( \c prompt , \c ui_locales , ...) */
    anch::rest::oauth2::Parameters parameters = {};

    /*! Query parameter of the route which starts the login: path to open after it, 512 characters at most (empty: it is
     *  not read) */
    std::string returnToParameter = "returnTo";

    /*! Path to open after the login when the request has none */
    std::string defaultReturnTo = "/";

    /*! Beginning of the cookies name: it is different for each \ref OidcLogin of a host */
    std::string cookieName = "oidc-login";

    /*! Maximum duration of a login */
    std::chrono::seconds lifetime = std::chrono::minutes(10);

    /*! Clock skew tolerated on the dates of the ID token */
    std::chrono::seconds leeway = std::chrono::seconds(60);

    /*! Duration between two attempts to read the metadata of a provider which is not available */
    std::chrono::seconds retryInterval = std::chrono::seconds(5);

    /*! Maximum time a login waits for the metadata which another thread is reading: the provider does not answer, and the
     *  login fails. The thread which reads them waits for the timeouts of the transport. */
    std::chrono::milliseconds discoveryWait = std::chrono::seconds(2);

    /*! Rules on the URLs of the provider */
    anch::rest::oauth2::UrlPolicy policy = {};

    /*! Metadata of a provider without discovery: they are read from the issuer when it is empty */
    std::optional<anch::rest::oauth2::ProviderMetadata> metadata = std::nullopt;

    /*! Clock (tests), \c std::chrono::system_clock by default */
    std::function<std::chrono::system_clock::time_point()> clock = {};
  };

  /*!
   * \brief Login delegated to an OpenID Connect provider (authorization code with PKCE)
   *
   * The application declares two anonymous routes: the first one sends the browser to the provider ( \ref start ), the
   * second one gets the authenticated user ( \ref finish ). What comes next (session, local token, roles) is made by
   * the application.
   * \snippet{trimleft} anch-rest/examples/oidc/oidcLogin.cpp routes
   *
   * - The metadata of the provider are read by the first login: the application starts when the provider is not
   *   available, and only the logins fail ( \ref Reason::UNAVAILABLE ) until it comes back. They are then kept ; the
   *   keys have their own cache and rotation ( \ref anch::jwt::RemoteKeySet ).
   * - A provider which does not answer keeps a thread until the timeouts of the transport: use short ones.
   * \snippet{trimleft} anch-rest/examples/client.cpp provider timeouts
   * - Each login has its cookie: several tabs can log in at the same time. The oldest ones are removed beyond 4 logins
   *   in progress, as the browser sends them with every request.
   * - The object can be shared between threads. The clients of the factory are used by one thread at a time.
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_REST_OIDC_EXPORT OidcLogin {

  private:
    /*! Provider: metadata and ID tokens verifier */
    struct Provider;

    // Attributes +
  private:
    /*! Clients factory */
    anch::rest::oauth2::ClientFactory _factory;

    /*! Options */
    anch::rest::oidc::OidcLoginOptions _options;

    /*! Cookies name, before the part of the login */
    std::string _cookiePrefix;

    /*! Cookies are sent over HTTPS only */
    bool _secure;

    /*! Protects the next attributes */
    mutable std::mutex _mutex;

    /*! Notified when the metadata have been read, or can not be */
    mutable std::condition_variable _discovered;

    /*! A thread is reading the metadata */
    mutable bool _discovering;

    /*! Provider, null until its metadata are read */
    mutable std::shared_ptr<const Provider> _provider;

    /*! Error of the last attempt to read the metadata */
    mutable std::string _error;

    /*! Date of this error */
    mutable std::optional<std::chrono::system_clock::time_point> _lastError;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref OidcLogin constructor: the provider is not called
     *
     * \param factory the clients factory
     * \param options the options
     *
     * \throw std::invalid_argument invalid options
     */
    OidcLogin(anch::rest::oauth2::ClientFactory factory, anch::rest::oidc::OidcLoginOptions options);

    /*!
     * Forbidden \ref OidcLogin copy constructor
     */
    OidcLogin(const OidcLogin&) = delete;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref OidcLogin destructor
     */
    ~OidcLogin();
    // Destructor -

    // Methods +
  public:
    /*!
     * Start a login
     *
     * \param request the request. Its return path is a path of the application: \c /pets?page=2 ; another site is
     *        refused ( \c https://example.com , \c //example.com ), and more than 512 characters.
     *
     * \return the redirection to the provider, with the login cookie
     *
     * \throw OidcError \c RETURN_TO or \c UNAVAILABLE
     */
    anch::rest::Response start(const anch::rest::Request& request) const;

    /*!
     * Finish a login: check that it was started by this browser, exchange the code and verify the ID token (asymmetric
     * signature, issuer, audience, authorized party, expiration, nonce)
     *
     * \param request the request of the browser sent back by the provider
     *
     * \return the authenticated user
     *
     * \throw OidcError the login failed
     */
    anch::rest::oidc::Identity finish(const anch::rest::Request& request) const;

    /*!
     * Remove the cookie of a login from the browser: to call on the response made by the application after
     * \ref finish (an \ref OidcError which is not caught already does it)
     *
     * \param request the request given to \ref finish
     * \param response the response
     */
    void clear(const anch::rest::Request& request, anch::rest::Response& response) const;

    /*!
     * Forbidden copy assignment
     */
    OidcLogin& operator=(const OidcLogin&) = delete;

  private:
    /*!
     * Current time
     *
     * \return the time of the clock
     */
    std::chrono::system_clock::time_point now() const;

    /*!
     * Get the provider: its metadata are read the first time
     *
     * \return the provider
     *
     * \throw OidcError \c UNAVAILABLE
     */
    std::shared_ptr<const Provider> provider() const;

    /*!
     * Make a provider
     *
     * \param metadata the metadata
     *
     * \return the provider
     *
     * \throw std::invalid_argument missing or refused endpoint
     */
    std::shared_ptr<const Provider> makeProvider(anch::rest::oauth2::ProviderMetadata metadata) const;

    /*!
     * Make the cookie of a login
     *
     * \param state the state of the login
     * \param value the value
     *
     * \return the cookie
     */
    anch::rest::SetCookie cookie(std::string_view state, std::string value) const;

    /*!
     * Find the cookie to remove at the end of a login
     *
     * \param request the request
     *
     * \return the expired cookie, empty when the browser has no cookie for this login
     */
    std::optional<anch::rest::SetCookie> expiredCookie(const anch::rest::Request& request) const;

    /*!
     * Find the login of a request
     *
     * \param request the request
     *
     * \return the login
     *
     * \throw OidcError \c STATE
     */
    anch::rest::oidc::LoginState login(const anch::rest::Request& request) const;

    /*!
     * Finish a login (see \ref finish )
     *
     * \param request the request
     *
     * \return the authenticated user
     */
    anch::rest::oidc::Identity authenticate(const anch::rest::Request& request) const;

    /*!
     * Verify an ID token
     *
     * \param provider the provider
     * \param token the ID token
     * \param nonce the nonce of the login
     *
     * \return the verified token
     *
     * \throw OidcError \c TOKEN or \c UNAVAILABLE
     */
    anch::jwt::Verified verify(const Provider& provider, const std::string& token, const std::string& nonce) const;
    // Methods -

  };

}  // anch::rest::oidc

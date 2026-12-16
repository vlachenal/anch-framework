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
// Minimal OpenID Connect provider: skeleton to copy, and identity provider of the tests.
//
// Implemented: discovery, JWK set, authorization code with PKCE (S256, mandatory), ID tokens, refresh tokens with
// rotation, client credentials, user information. Users, clients and grants are behind three interfaces.
//
// NOT for production as it is. Missing, among others:
// - user accounts: registration, password hashes, second factor, limit on the login attempts ;
// - sessions (single sign-on), logout, consent page ;
// - revocation of the tokens of a code or of a refresh token used twice (RFC 9700) ;
// - persistent signing keys and their rotation (the key is generated at startup by default) ;
// - grants shared between processes (the memory store needs a single nginx worker process).
#pragma once

#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "crypto/keys.hpp"
#include "rest/api.hpp"

namespace oidc {

  /*! User: claims of its tokens */
  struct User {
    /*! Identifier ( \c sub ): never reused, it is not the login */
    std::string subject;
    /*! Display name */
    std::string name;
    /*! E-mail */
    std::string email;
    /*! Roles */
    std::vector<std::string> roles = {};
  };

  /*! Registered client */
  struct Client {
    /*! Identifier */
    std::string id;
    /*! Secret, empty for a public client (example only: store a hash) */
    std::string secret = {};
    /*! Redirection URIs: compared exactly */
    std::vector<std::string> redirectUris = {};
    /*! Allowed scopes */
    std::vector<std::string> scopes = {};
    /*! The client can get tokens for itself (grant \c client_credentials ), it needs a secret */
    bool service = false;
  };

  /*! Authorization code or refresh token */
  struct Grant {
    /*! Kind: a code is not accepted as refresh token, nor the opposite */
    enum class Kind { CODE, REFRESH_TOKEN } kind;
    /*! Client identifier */
    std::string client;
    /*! User identifier */
    std::string subject;
    /*! Granted scopes */
    std::vector<std::string> scopes;
    /*! Expiration */
    std::chrono::system_clock::time_point expiration;
    /*! Redirection URI (code) */
    std::string redirectUri = {};
    /*! Code challenge (code) */
    std::string codeChallenge = {};
    /*! Nonce of the ID token (code) */
    std::string nonce = {};
  };

  //! [stores]
  /*! Users: to implement over a database, a directory, ... */
  class UserStore {
  public:
    virtual ~UserStore() = default;
    /*! Check the password of a user */
    virtual std::optional<User> authenticate(std::string_view login, std::string_view password) = 0;
    /*! Find a user by its identifier, empty when it does not exist anymore or is disabled */
    virtual std::optional<User> find(std::string_view subject) = 0;
  };

  /*! Registered clients */
  class ClientStore {
  public:
    virtual ~ClientStore() = default;
    /*! Find a client by its identifier */
    virtual std::optional<Client> find(std::string_view id) = 0;
  };

  /*! Codes and refresh tokens */
  class GrantStore {
  public:
    virtual ~GrantStore() = default;
    /*! Save a grant. The key is a digest: the store does not know the codes nor the tokens */
    virtual void save(const std::string& key, const Grant& grant) = 0;
    /*! Read and remove a grant, in one atomic operation: it is used once */
    virtual std::optional<Grant> take(const std::string& key) = 0;
  };
  //! [stores]

  /*! Users in memory, for demonstrations and tests: passwords are in clear text */
  class MemoryUsers: public UserStore {
  private:
    struct Account {
      User user;
      std::string password;
    };
    std::map<std::string, Account, std::less<>> _accounts;

  public:
    /*! Add a user */
    void add(const std::string& login, const std::string& password, User user);
    virtual std::optional<User> authenticate(std::string_view login, std::string_view password) override;
    virtual std::optional<User> find(std::string_view subject) override;
  };

  /*! Clients in memory */
  class MemoryClients: public ClientStore {
  private:
    std::vector<Client> _clients;

  public:
    explicit MemoryClients(std::vector<Client> clients);
    virtual std::optional<Client> find(std::string_view id) override;
  };

  /*! Grants in memory of one process */
  class MemoryGrants: public GrantStore {
  private:
    std::function<std::chrono::system_clock::time_point()> _clock;
    std::mutex _mutex;
    std::map<std::string, Grant> _grants;

  public:
    /*! Clock: the one of the provider options, system clock when it is empty */
    explicit MemoryGrants(std::function<std::chrono::system_clock::time_point()> clock = {});
    virtual void save(const std::string& key, const Grant& grant) override;
    virtual std::optional<Grant> take(const std::string& key) override;
  };

  /*! Options of the provider */
  struct Options {
    /*! Issuer: public URL of the provider. Its path is the prefix of the routes. */
    std::string issuer;
    /*! Audience of the access tokens (API which accept them), the issuer when it is empty */
    std::string audience = {};
    /*! Lifetime of the codes */
    std::chrono::seconds codeLifetime = std::chrono::seconds(60);
    /*! Lifetime of the access and ID tokens */
    std::chrono::seconds tokenLifetime = std::chrono::minutes(5);
    /*! Lifetime of the refresh tokens */
    std::chrono::seconds refreshLifetime = std::chrono::hours(24);
    /*! Signing key (P-256), generated when it is empty: tokens are lost on restart */
    std::optional<anch::crypto::PrivateKey<>> key = std::nullopt;
    /*! Clock (tests) */
    std::function<std::chrono::system_clock::time_point()> clock = {};
  };

  /*!
   * Make the API of the provider
   *
   * \param options the options
   * \param users the users
   * \param clients the clients
   * \param grants the codes and refresh tokens, in memory with the clock of the options when it is null
   *
   * \return the API
   */
  std::unique_ptr<anch::rest::Api> makeApi(Options options, std::shared_ptr<UserStore> users,
					   std::shared_ptr<ClientStore> clients,
					   std::shared_ptr<GrantStore> grants = nullptr);

}

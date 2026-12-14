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

#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "jwt/keys.hpp"

namespace anch::jwt {

  /*!
   * \brief Verification keys of a \ref Verifier
   *
   * Key sets are shared by the threads which verify tokens: \ref keys is called concurrently.
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_JSON_JWT_EXPORT KeySet {

    // Constructors +
  public:
    /*!
     * \ref KeySet default constructor
     */
    KeySet() = default;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref KeySet destructor
     */
    virtual ~KeySet();
    // Destructor -

    // Methods +
  public:
    /*!
     * Get the keys which can verify a token
     *
     * \param keyId the key identifier of the token ( \c kid ), empty when the token has none
     *
     * \return the keys (a snapshot: it stays valid while the set changes)
     *
     * \throw JwtError keys are not available ( \c KEY )
     */
    virtual std::shared_ptr<const std::vector<anch::jwt::VerificationKey>>
    keys(const std::optional<std::string>& keyId) const = 0;
    // Methods -

  };

  /*!
   * \brief Fixed verification keys
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_JSON_JWT_EXPORT StaticKeySet: public anch::jwt::KeySet {

    // Attributes +
  private:
    /*! Keys */
    std::shared_ptr<const std::vector<anch::jwt::VerificationKey>> _keys;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref StaticKeySet constructor
     *
     * \param keys the keys
     *
     * \throw std::invalid_argument no key
     */
    explicit StaticKeySet(std::vector<anch::jwt::VerificationKey> keys);
    // Constructors -

    // Methods +
  public:
    /*!
     * Get the keys
     *
     * \param keyId the key identifier of the token (unused)
     *
     * \return the keys
     */
    virtual std::shared_ptr<const std::vector<anch::jwt::VerificationKey>>
    keys(const std::optional<std::string>& keyId) const override;
    // Methods -

  };

  /*!
   * \brief JWK set document read by a \ref JwksFetcher
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct JwksDocument {
    /*! JWK set JSON object */
    std::string json;

    /*! Cache duration given by the issuer (HTTP \c Cache-Control \c max-age ), empty when it gives none */
    std::optional<std::chrono::seconds> maxAge = std::nullopt;
  };

  /*!
   * JWK set reader (HTTP request to the \c jwks_uri of the issuer, file, ...): throws any exception on failure
   *
   * \since 0.5
   */
  using JwksFetcher = std::function<anch::jwt::JwksDocument()>;

  /*!
   * \brief Cache and rotation options of \ref RemoteKeySet
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct RemoteKeySetOptions {
    /*! Cache duration of the keys when the issuer gives no \c max-age */
    std::chrono::seconds ttl = std::chrono::minutes(5);

    /*! Minimum cache duration ( \c max-age of the issuer is bounded) */
    std::chrono::seconds minTtl = std::chrono::seconds(30);

    /*! Maximum cache duration ( \c max-age of the issuer is bounded) */
    std::chrono::seconds maxTtl = std::chrono::hours(24);

    /*! Minimum delay between two reads of the JWK set when a token names an unknown key (rotation), and between two
     *  attempts after a failure: unknown \c kid of forged tokens can not flood the issuer */
    std::chrono::seconds refreshInterval = std::chrono::seconds(30);

    /*! Keys are still used this long after their expiration when the JWK set can not be read (issuer unavailable) */
    std::chrono::seconds staleTtl = std::chrono::hours(1);

    /*! Clock ( \c std::chrono::steady_clock::now when empty) */
    std::function<std::chrono::steady_clock::time_point()> clock = {};
  };

  /*!
   * \brief JWK set of an issuer read by a \ref JwksFetcher , with cache and key rotation
   *
   * - the JWK set is read at the first verification (or by \ref refresh ), then kept for its cache duration (
   *   \c max-age of the issuer bounded by \ref RemoteKeySetOptions::minTtl and \ref RemoteKeySetOptions::maxTtl , or
   *   \ref RemoteKeySetOptions::ttl ) ; unusable keys are ignored ( \ref readJwks ) ;
   * - rotation: a token which names an unknown key ( \c kid ) reads the JWK set again, at most once by
   *   \ref RemoteKeySetOptions::refreshInterval ;
   * - failures (network, invalid document, no usable key): previous keys are used up to
   *   \ref RemoteKeySetOptions::staleTtl after their expiration, then tokens are refused ( \ref JwtError \c KEY ) ;
   *   reads are attempted at most once by \ref RemoteKeySetOptions::refreshInterval .
   *
   * One thread reads the JWK set at a time: the others wait for it when they have no key, and use the current keys
   * otherwise.
   * \snippet{trimleft} anch-json/jwt/examples/jwt.cpp jwks
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_JSON_JWT_EXPORT RemoteKeySet: public anch::jwt::KeySet {

    // Attributes +
  private:
    /*! JWK set reader */
    anch::jwt::JwksFetcher _fetcher;

    /*! Options */
    anch::jwt::RemoteKeySetOptions _options;

    /*! Read serialization */
    mutable std::mutex _fetchMutex;

    /*! State lock */
    mutable std::mutex _mutex;

    /*! Current keys (empty before the first successful read) */
    mutable std::shared_ptr<const std::vector<anch::jwt::VerificationKey>> _keys;

    /*! Expiration of the current keys */
    mutable std::chrono::steady_clock::time_point _expiration;

    /*! Last read attempt */
    mutable std::optional<std::chrono::steady_clock::time_point> _lastAttempt;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref RemoteKeySet constructor (the JWK set is read at the first verification)
     *
     * \param fetcher the JWK set reader
     * \param options the cache options
     *
     * \throw std::invalid_argument empty fetcher, or durations which are not positive or not ordered
     */
    explicit RemoteKeySet(anch::jwt::JwksFetcher fetcher, anch::jwt::RemoteKeySetOptions options = {});

    /*!
     * Forbidden \ref RemoteKeySet copy constructor
     */
    RemoteKeySet(const RemoteKeySet&) = delete;
    // Constructors -

    // Methods +
  public:
    /*!
     * Get the keys: cached keys, read again when they have expired or when \c keyId is unknown
     *
     * \param keyId the key identifier of the token
     *
     * \return the keys
     *
     * \throw JwtError no key available ( \c KEY )
     */
    virtual std::shared_ptr<const std::vector<anch::jwt::VerificationKey>>
    keys(const std::optional<std::string>& keyId) const override;

    /*!
     * Read the JWK set now (startup check, ...)
     *
     * \throw JwtError the JWK set can not be read or has no usable key ( \c KEY ): previous keys are kept
     */
    void refresh() const;

    /*!
     * Forbidden copy assignment
     */
    RemoteKeySet& operator=(const RemoteKeySet&) = delete;

  private:
    /*!
     * Current time
     *
     * \return the time of the clock
     */
    std::chrono::steady_clock::time_point now() const;

    /*!
     * Read the JWK set (with \ref _fetchMutex locked)
     *
     * \param force read even when the last attempt is recent
     *
     * \return \c false when it was not read (recent attempt) or failed
     *
     * \throw JwtError read failure when \c force is set
     */
    bool fetch(bool force) const;
    // Methods -

  };

}  // anch::jwt

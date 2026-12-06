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

#include "anch-cache-export.hpp"

#include <chrono>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anch::cache {

  /*!
   * \brief What a cache does when its server fails
   *
   * \since 0.3
   */
  enum class Failures {
    /*! A failed read is a missing value and a failed write is ignored (a warning is logged) */
    MISS,
    /*! A \ref CacheException is raised */
    THROW
  };

  /*!
   * \brief Store configuration: a sub-section of the \c anch::cache configuration section
   *
   * Every key but \c driver is a driver parameter. Parameters of every driver:
   * - \c ttl : default time to live of the values in milliseconds, \c 0 (without limit) by default ;
   * - \c failures : \c miss or \c throw (see \ref anch::cache::Failures "Failures"), default of the driver.
   *
   * \since 0.3
   */
  struct ANCH_CACHE_EXPORT StoreConfiguration {
    /*! Store name */
    std::string name{};
    /*! Driver name: \c memory , \c memcached , ... */
    std::string driver{};
    /*! Driver parameters */
    std::map<std::string, std::string, std::less<>> parameters{};

    /*!
     * Get a parameter
     *
     * \param key the parameter key
     *
     * \return the parameter value, if any
     */
    std::optional<std::string_view> parameter(std::string_view key) const;
  };

  /*!
   * \brief Store of bytes values by text keys: implemented by cache drivers
   *
   * Stores are shared by threads. Their methods raise a \ref CacheException when the server fails:
   * \ref anch::cache::RemoteCache "RemoteCache" applies the \ref anch::cache::Failures "Failures" policy of the store.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_CACHE_EXPORT Store {

    // Attributes +
  private:
    /*! Store name */
    std::string _name;
    /*! Default time to live */
    std::chrono::milliseconds _ttl;
    /*! Failures policy */
    anch::cache::Failures _failures;
    // Attributes -

    // Constructors +
  protected:
    /*!
     * \ref Store constructor: reads the \c ttl and \c failures parameters
     *
     * \param configuration the store configuration
     * \param failures the failures policy of the driver, when \c failures is not set
     *
     * \throw anch::cache::CacheException when a parameter is invalid
     */
    Store(const anch::cache::StoreConfiguration& configuration, anch::cache::Failures failures);

  public:
    Store(const Store&) = delete;

    /*!
     * \ref Store destructor
     */
    virtual ~Store();
    // Constructors -

    // Methods +
  public:
    /*!
     * Get a value
     *
     * \param key the key
     *
     * \return the value, \c std::nullopt when it is missing
     */
    virtual std::optional<std::string> get(std::string_view key) = 0;

    /*!
     * Get values (one \ref get by key by default)
     *
     * \param keys the keys
     *
     * \return the values, in the keys order
     */
    virtual std::vector<std::optional<std::string>> getAll(std::span<const std::string> keys);

    /*!
     * Put a value, replacing the previous one
     *
     * \param key the key
     * \param value the value
     * \param ttl the time to live (\c 0 : without limit)
     */
    virtual void set(std::string_view key, std::string_view value, std::chrono::milliseconds ttl) = 0;

    /*!
     * Put a value when there is none
     *
     * \param key the key
     * \param value the value
     * \param ttl the time to live (\c 0 : without limit)
     *
     * \return \c true when the value has been put
     */
    virtual bool add(std::string_view key, std::string_view value, std::chrono::milliseconds ttl) = 0;

    /*!
     * Remove a value
     *
     * \param key the key
     */
    virtual void remove(std::string_view key) = 0;
    // Methods -

    // Accessors +
  public:
    /*!
     * Store name
     *
     * \return the name
     */
    const std::string& name() const;

    /*!
     * Default time to live of the values
     *
     * \return the time to live (\c 0 : without limit)
     */
    std::chrono::milliseconds ttl() const;

    /*!
     * Failures policy
     *
     * \return the policy
     */
    anch::cache::Failures failures() const;
    // Accessors -

  };

}  // anch::cache

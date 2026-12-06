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

#include "cache/store.hpp"

#include <chrono>
#include <map>
#include <mutex>

namespace anch::cache {

  /*!
   * \brief In-process store: tests and development (driver \c memory )
   *
   * Values are kept until they expire or are removed: there is no size limit (use \ref LocalCache for an in-process
   * cache in production).
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_CACHE_EXPORT MemoryStore: public anch::cache::Store {

    // Inner types +
  private:
    /*!
     * Stored value
     */
    struct Value {
      /*! Bytes */
      std::string bytes;
      /*! Expiration time */
      std::chrono::steady_clock::time_point expires;
    };
    // Inner types -

    // Attributes +
  private:
    /*! Values */
    std::map<std::string, Value, std::less<>> _values;
    /*! Values mutex */
    std::mutex _mutex;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref MemoryStore constructor
     *
     * \param configuration the store configuration (\c failures : \c throw by default)
     */
    explicit MemoryStore(const anch::cache::StoreConfiguration& configuration = {});

    /*!
     * \ref MemoryStore destructor
     */
    virtual ~MemoryStore();
    // Constructors -

    // Methods +
  public:
    /*!
     * Get a value
     *
     * \param key the key
     *
     * \return the value, \c std::nullopt when it is missing or expired
     */
    std::optional<std::string> get(std::string_view key) override;

    /*!
     * Put a value
     *
     * \param key the key
     * \param value the value
     * \param ttl the time to live (\c 0 : without limit)
     */
    void set(std::string_view key, std::string_view value, std::chrono::milliseconds ttl) override;

    /*!
     * Put a value when there is none
     *
     * \param key the key
     * \param value the value
     * \param ttl the time to live (\c 0 : without limit)
     *
     * \return \c true when the value has been put
     */
    bool add(std::string_view key, std::string_view value, std::chrono::milliseconds ttl) override;

    /*!
     * Remove a value
     *
     * \param key the key
     */
    void remove(std::string_view key) override;
    // Methods -

  };

}  // anch::cache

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

#include <chrono>
#include <concepts>
#include <functional>
#include <optional>
#include <type_traits>
#include <vector>

namespace anch::cache {

  /*!
   * \brief Cache: values of type \c V by keys of type \c K
   *
   * Common API of caches: local cache (\ref LocalCache ) and distributed caches. Applications read the cache, load the
   * value from its source when it is missing and put it in the cache (cache-aside), and remove keys when their source
   * changes. Guarantees (time to live, persistence, access cost) depend on the implementation.
   *
   * Implementations are thread safe.
   *
   * \tparam K the keys type
   * \tparam V the values type (copied: use \c std::shared_ptr<const T> to share immutable values)
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  template<typename K, typename V>
  class Cache {

    // Constructors +
  public:
    /*!
     * \ref Cache destructor
     */
    virtual ~Cache() = default;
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
    virtual std::optional<V> get(const K& key) = 0;

    /*!
     * Get values
     *
     * \param keys the keys
     *
     * \return the values, in the keys order (\c std::nullopt for missing ones)
     */
    virtual std::vector<std::optional<V>> getAll(const std::vector<K>& keys) = 0;

    /*!
     * Put a value with the default time to live of the cache, replacing the previous one
     *
     * \param key the key
     * \param value the value
     */
    virtual void put(const K& key, const V& value) = 0;

    /*!
     * Put a value, replacing the previous one
     *
     * \param key the key
     * \param value the value
     * \param ttl the time to live (\c 0 : without limit)
     */
    virtual void put(const K& key, const V& value, std::chrono::milliseconds ttl) = 0;

    /*!
     * Put a value when there is none, with the default time to live of the cache
     *
     * \param key the key
     * \param value the value
     *
     * \return \c true when the value has been put, \c false when the key already has a value
     */
    virtual bool putIfAbsent(const K& key, const V& value) = 0;

    /*!
     * Remove a value (nothing is done when there is none)
     *
     * \param key the key
     */
    virtual void remove(const K& key) = 0;

    /*!
     * Get a value, or load it and put it in the cache when it is missing
     *
     * \tparam F the loader type: a function without parameter which returns a value
     *
     * \param key the key
     * \param loader the function which loads the value from its source
     *
     * \return the value
     *
     * \throw the exception of the loader (nothing is put)
     */
    template<typename F>
    requires std::invocable<F&> && std::convertible_to<std::invoke_result_t<F&>, V>
    V getOrLoad(const K& key, F&& loader);

  protected:
    /*!
     * Get a value, or load it and put it in the cache when it is missing: called by \ref getOrLoad . The default
     * implementation calls \ref get , then the loader and \ref put . Implementations can load a key once at a time.
     *
     * \param key the key
     * \param loader the function which loads the value from its source
     *
     * \return the value
     */
    virtual V load(const K& key, const std::function<V()>& loader);
    // Methods -

  };

}  // anch::cache

#include "cache/impl/cache.hpp"

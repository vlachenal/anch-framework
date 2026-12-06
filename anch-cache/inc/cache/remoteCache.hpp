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

#include "cache/cache.hpp"
#include "cache/cacheException.hpp"
#include "cache/store.hpp"
#include "codec/codec.hpp"

#include <exception>
#include <format>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>

namespace anch::cache::detail {

  /*!
   * Log a store failure ignored by the \ref anch::cache::Failures::MISS policy
   *
   * \param cache the cache name
   * \param operation the operation
   * \param error the error
   */
  ANCH_CACHE_EXPORT void failure(std::string_view cache, std::string_view operation, const std::exception& error);

  /*!
   * Log a value which can not be read (removed from the store)
   *
   * \param cache the cache name
   * \param key the store key
   * \param error the error
   */
  ANCH_CACHE_EXPORT void invalidValue(std::string_view cache, std::string_view key, const std::exception& error);

}  // anch::cache::detail

namespace anch::cache {

  /*!
   * \brief Distributed cache: values serialized by a codec in a \ref Store
   *
   * Keys are converted to text by \c std::format and prefixed by the cache name: \c \<name\>:\<key\> . Values are
   * serialized by the codec \c C (anch-codec: \c anch::codec::Json , \c anch::codec::Text , ...): a cache has one
   * values type and one codec ; the content type is not stored. A value which can not be read (codec changed between
   * two versions of the application) is a missing value: it is removed and a warning is logged.
   *
   * Store failures follow the store policy (\ref anch::cache::Failures "Failures"): missing values and ignored
   * writes (warnings) or exceptions. \ref getOrLoad loads a key once at a time in the process (no distributed lock).
   *
   * \tparam K the keys type (formattable by \c std::format )
   * \tparam V the values type (default constructible, serialized and deserialized by \c C )
   * \tparam C the codec
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  template<typename K, typename V, typename C>
  requires anch::codec::Serializer<C, V> && anch::codec::Deserializer<C, V> && std::default_initializable<V>
  class RemoteCache: public anch::cache::Cache<K, V> {

    // Attributes +
  private:
    /*! Store */
    std::shared_ptr<anch::cache::Store> _store;
    /*! Cache name */
    std::string _name;
    /*! Keys which are loaded */
    std::map<std::string, std::shared_future<V>, std::less<>> _loading;
    /*! Loads mutex */
    std::mutex _mutex;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref RemoteCache constructor
     *
     * \param store the store (default time to live and failures policy)
     * \param name the cache name: prefix of its keys
     *
     * \throw anch::cache::CacheException when the store is \c nullptr
     */
    RemoteCache(std::shared_ptr<anch::cache::Store> store, std::string name);

    RemoteCache(const RemoteCache&) = delete;

    /*!
     * \ref RemoteCache destructor
     */
    virtual ~RemoteCache() = default;
    // Constructors -

    // Methods +
  public:
    /*!
     * Get a value
     *
     * \param key the key
     *
     * \return the value, \c std::nullopt when it is missing (or unreadable)
     */
    std::optional<V> get(const K& key) override;

    /*!
     * Get values
     *
     * \param keys the keys
     *
     * \return the values, in the keys order
     */
    std::vector<std::optional<V>> getAll(const std::vector<K>& keys) override;

    /*!
     * Put a value with the default time to live of the store
     *
     * \param key the key
     * \param value the value
     */
    void put(const K& key, const V& value) override;

    /*!
     * Put a value
     *
     * \param key the key
     * \param value the value
     * \param ttl the time to live (\c 0 : without limit)
     */
    void put(const K& key, const V& value, std::chrono::milliseconds ttl) override;

    /*!
     * Put a value when there is none, with the default time to live of the store
     *
     * \param key the key
     * \param value the value
     *
     * \return \c true when the value has been put (\c false on ignored failure)
     */
    bool putIfAbsent(const K& key, const V& value) override;

    /*!
     * Remove a value
     *
     * \param key the key
     */
    void remove(const K& key) override;

    /*!
     * Store key of a key
     *
     * \param key the key
     *
     * \return \c \<name\>:\<key\>
     */
    std::string keyOf(const K& key) const;
    // Methods -

    // Accessors +
  public:
    /*!
     * Cache name
     *
     * \return the name
     */
    const std::string& name() const;

    /*!
     * Store
     *
     * \return the store
     */
    const std::shared_ptr<anch::cache::Store>& store() const;
    // Accessors -

  protected:
    /*!
     * Get a value, or load it once at a time in the process
     *
     * \param key the key
     * \param loader the function which loads the value
     *
     * \return the value
     */
    V load(const K& key, const std::function<V()>& loader) override;

  private:
    /*!
     * Serialize a value
     *
     * \param value the value
     *
     * \return the bytes
     */
    static std::string encode(const V& value);

    /*!
     * Read a value, removed when it is invalid
     *
     * \param key the store key
     * \param bytes the bytes
     *
     * \return the value, \c std::nullopt when it is invalid
     */
    std::optional<V> decode(const std::string& key, const std::string& bytes);

    /*!
     * Call the store with the failures policy
     *
     * \param operation the operation name
     * \param call the store call
     * \param fallback the result of an ignored failure
     *
     * \return the result
     */
    template<typename R, typename F>
    R guard(std::string_view operation, F&& call, R fallback);

    /*!
     * Call the store with the failures policy
     *
     * \param operation the operation name
     * \param call the store call
     */
    template<typename F>
    void guard(std::string_view operation, F&& call);
    // Methods -

  };

}  // anch::cache

#include "cache/impl/remoteCache.hpp"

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

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <future>
#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <tuple>
#include <unordered_map>
#include <vector>

#include "cache/cache.hpp"

namespace anch::cache {

  /*!
   * \brief Cause of the removal of a local cache entry
   *
   * \since 0.3
   */
  enum class RemovalCause {
    /*! Removed by \ref LocalCache::remove or \ref LocalCache::clear */
    REMOVED,
    /*! Replaced by a new value */
    REPLACED,
    /*! Expired (time to live, or delay since the last access) */
    EXPIRED,
    /*! Evicted because the cache was full (number of entries or weight) */
    SIZE
  };

  /*!
   * \brief Statistics of a local cache
   *
   * \since 0.3
   */
  struct CacheStats {
    /*! Values found */
    std::uint64_t hits = 0;
    /*! Values missing or expired */
    std::uint64_t misses = 0;
    /*! Values loaded by \ref Cache::getOrLoad */
    std::uint64_t loads = 0;
    /*! Loader exceptions */
    std::uint64_t loadFailures = 0;
    /*! Entries evicted because the cache was full */
    std::uint64_t evictions = 0;

    /*!
     * Proportion of found values
     *
     * \return hits / (hits + misses), \c 1 without request
     */
    double hitRate() const;
  };

  /*!
   * \brief Options of a local cache
   *
   * \tparam K the keys type
   * \tparam V the values type
   *
   * \since 0.3
   */
  template<typename K, typename V>
  struct LocalCacheOptions {
    /*! Maximum number of entries, \c 0 without limit */
    std::size_t maximumSize = 0;
    /*! Maximum total weight of the entries (needs \ref weigher ), \c 0 without limit */
    std::size_t maximumWeight = 0;
    /*! Weight of an entry (for instance its size in bytes), called when it is put ; \c 1 by default */
    std::function<std::size_t(const K&, const V&)> weigher{};
    /*! Default time to live of the entries (\c put without delay), \c 0 without limit */
    std::chrono::milliseconds expireAfterWrite{0};
    /*! Delay without access after which an entry expires, \c 0 without limit */
    std::chrono::milliseconds expireAfterAccess{0};
    /*! Number of segments (rounded to a power of 2), \c 0 to choose it from the number of hardware threads */
    std::size_t segments = 0;
    /*! Function called when an entry is removed, outside of locks (its exceptions are ignored) */
    std::function<void(const K&, const V&, RemovalCause)> listener{};
  };

  /*!
   * \brief In-process cache, for values read very often
   *
   * Values are stored as they are (without serialization) in segments: the hash of a key chooses its segment, and each
   * segment has its own lock, entries table and least recently used list. Concurrent accesses to different segments
   * do not wait for each other. Limits (number of entries, weight) are shared between segments: the least recently
   * used entry of the segment is evicted when it is full (approximate LRU for the whole cache).
   *
   * Expired entries are removed when they are read, and a few of them when values are put in their segment
   * (\ref cleanUp removes all of them): no thread is started.
   *
   * \ref getOrLoad loads a key once at a time: concurrent requests of the same key wait for the first loader result
   * (or exception). A loader must not request its own key. A value put or removed during its load is not replaced by
   * the loaded value.
   *
   * \tparam K the keys type (hashable, comparable, copyable)
   * \tparam V the values type (copyable ; use \c std::shared_ptr<const T> to share immutable values)
   * \tparam Hash the keys hash function
   * \tparam Clock the clock of expirations (\c now() static function, tests can provide their own)
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  template<typename K, typename V, typename Hash = std::hash<K>, typename Clock = std::chrono::steady_clock>
  class LocalCache: public Cache<K, V> {

    // Inner types +
  private:
    /*! Time point of the clock */
    using TimePoint = typename Clock::time_point;

    /*! Least recently used list: keys of the entries table, most recently used first */
    using Recency = std::list<const K*>;

    /*!
     * Cache entry
     */
    struct Entry {
      /*! Value */
      V value;
      /*! Expiration time */
      TimePoint expires;
      /*! Last access time */
      TimePoint accessed;
      /*! Weight */
      std::size_t weight;
      /*! Position in the least recently used list */
      typename Recency::iterator position;
    };

    /*!
     * Key which is loaded
     */
    struct Loading {
      /*! Result of the load */
      std::shared_future<V> future;
      /*! \c true when the key has been put or removed during the load */
      bool invalidated = false;
    };

    /*! Entries table */
    using Entries = std::unordered_map<K, Entry, Hash>;

    /*!
     * Segment of the cache (aligned on cache lines: segments locks are not shared)
     */
    struct alignas(64) Segment {
      /*! Lock */
      std::mutex mutex;
      /*! Entries */
      Entries entries;
      /*! Least recently used list */
      Recency recency;
      /*! Keys which are loaded */
      std::unordered_map<K, Loading, Hash> loading;
      /*! Total weight */
      std::size_t weight = 0;
    };

    /*! Removed entries to notify */
    using Removals = std::vector<std::tuple<K, V, RemovalCause>>;
    // Inner types -

    // Attributes +
  private:
    /*! Options */
    LocalCacheOptions<K, V> _options;
    /*! Number of segments - 1 */
    std::size_t _mask;
    /*! Segments */
    std::unique_ptr<Segment[]> _segments;
    /*! Maximum number of entries by segment, \c 0 without limit */
    std::size_t _segmentSize;
    /*! Maximum weight by segment, \c 0 without limit */
    std::size_t _segmentWeight;
    /*! Keys hash function */
    Hash _hash;
    /*! Hits */
    std::atomic<std::uint64_t> _hits;
    /*! Misses */
    std::atomic<std::uint64_t> _misses;
    /*! Loads */
    std::atomic<std::uint64_t> _loads;
    /*! Load failures */
    std::atomic<std::uint64_t> _loadFailures;
    /*! Evictions */
    std::atomic<std::uint64_t> _evictions;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref LocalCache constructor
     *
     * \param options the options
     * \param hash the keys hash function
     *
     * \throw std::invalid_argument when \c maximumWeight is set without \c weigher , or when a delay is negative
     */
    explicit LocalCache(LocalCacheOptions<K, V> options = {}, Hash hash = Hash());

    LocalCache(const LocalCache&) = delete;

    LocalCache(LocalCache&&) = delete;

    /*!
     * \ref LocalCache destructor (no removal is notified)
     */
    virtual ~LocalCache() = default;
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
    std::optional<V> get(const K& key) override;

    /*!
     * Get values
     *
     * \param keys the keys
     *
     * \return the values, in the keys order (\c std::nullopt for missing ones)
     */
    std::vector<std::optional<V>> getAll(const std::vector<K>& keys) override;

    /*!
     * Put a value with the default time to live (\c expireAfterWrite ), replacing the previous one
     *
     * \param key the key
     * \param value the value
     */
    void put(const K& key, const V& value) override;

    /*!
     * Put a value, replacing the previous one
     *
     * \param key the key
     * \param value the value
     * \param ttl the time to live (\c 0 : without limit)
     */
    void put(const K& key, const V& value, std::chrono::milliseconds ttl) override;

    /*!
     * Put a value when there is none (or when it has expired), with the default time to live
     *
     * \param key the key
     * \param value the value
     *
     * \return \c true when the value has been put
     */
    bool putIfAbsent(const K& key, const V& value) override;

    /*!
     * Remove a value
     *
     * \param key the key
     */
    void remove(const K& key) override;

    /*!
     * Remove every value
     */
    void clear();

    /*!
     * Remove expired entries
     */
    void cleanUp();

    /*!
     * Number of entries, including expired ones which have not been removed yet
     *
     * \return the number of entries
     */
    std::size_t size() const;

    /*!
     * Statistics
     *
     * \return the statistics
     */
    CacheStats stats() const;

    /*!
     * Number of segments
     *
     * \return the number of segments
     */
    std::size_t segments() const;

  protected:
    /*!
     * Get a value, or load it once at a time
     *
     * \param key the key
     * \param loader the function which loads the value
     *
     * \return the value
     */
    V load(const K& key, const std::function<V()>& loader) override;

  private:
    /*!
     * Segment of a key
     *
     * \param key the key
     *
     * \return the segment
     */
    Segment& segmentOf(const K& key) const;

    /*!
     * Expiration time of a value put now
     *
     * \param now the current time
     * \param ttl the time to live (\c 0 : without limit)
     *
     * \return the expiration time
     */
    static TimePoint expiration(TimePoint now, std::chrono::milliseconds ttl);

    /*!
     * Check if an entry has expired
     *
     * \param entry the entry
     * \param now the current time
     *
     * \return \c true when it has expired
     */
    bool expired(const Entry& entry, TimePoint now) const;

    /*!
     * Put a value in a locked segment
     *
     * \param segment the segment
     * \param key the key
     * \param value the value
     * \param now the current time
     * \param ttl the time to live
     * \param removals the removals to notify
     */
    void store(Segment& segment, const K& key, const V& value, TimePoint now, std::chrono::milliseconds ttl,
	       Removals& removals);

    /*!
     * Remove an entry of a locked segment
     *
     * \param segment the segment
     * \param iter the entry
     * \param cause the removal cause
     * \param removals the removals to notify
     */
    void erase(Segment& segment, typename Entries::iterator iter, RemovalCause cause, Removals& removals);

    /*!
     * Remove the expired entries of a locked segment, from the least recently used
     *
     * \param segment the segment
     * \param now the current time
     * \param limit the maximum number of entries to check
     * \param removals the removals to notify
     */
    void purge(Segment& segment, TimePoint now, std::size_t limit, Removals& removals);

    /*!
     * Mark a key which is loaded as invalidated (locked segment)
     *
     * \param segment the segment
     * \param key the key
     */
    static void invalidate(Segment& segment, const K& key);

    /*!
     * Notify removals, outside of locks
     *
     * \param removals the removals
     */
    void notify(Removals& removals);
    // Methods -

  };

}  // anch::cache

#include "cache/impl/localCache.hpp"

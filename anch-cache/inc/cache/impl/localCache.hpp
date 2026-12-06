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

#include <algorithm>
#include <bit>
#include <stdexcept>
#include <thread>

namespace anch::cache {

  inline double
  CacheStats::hitRate() const {
    const std::uint64_t requests = hits + misses;
    return (requests == 0) ? 1.0 : static_cast<double>(hits) / static_cast<double>(requests);
  }

  // Constructors +
  template<typename K, typename V, typename H, typename C>
  LocalCache<K, V, H, C>::LocalCache(LocalCacheOptions<K, V> options, H hash):
    _options(std::move(options)), _mask(0), _segments(), _segmentSize(0), _segmentWeight(0), _hash(std::move(hash)),
    _hits(0), _misses(0), _loads(0), _loadFailures(0), _evictions(0) {
    if(_options.maximumWeight != 0 && !_options.weigher) {
      throw std::invalid_argument("Local cache: maximumWeight needs a weigher");
    }
    if(_options.expireAfterWrite.count() < 0 || _options.expireAfterAccess.count() < 0) {
      throw std::invalid_argument("Local cache: negative expiration delay");
    }
    std::size_t count = _options.segments;
    if(count == 0) {
      count = 2 * std::max(1u, std::thread::hardware_concurrency());
      if(_options.maximumSize != 0) {
	// At least 16 entries by segment: the LRU order of small caches stays close to a global one
	count = std::min(count, std::max<std::size_t>(1, _options.maximumSize / 16));
      }
    }
    count = std::bit_ceil(count);
    _mask = count - 1;
    _segments = std::make_unique<Segment[]>(count);
    if(_options.maximumSize != 0) {
      _segmentSize = (_options.maximumSize + count - 1) / count;
    }
    if(_options.maximumWeight != 0) {
      _segmentWeight = (_options.maximumWeight + count - 1) / count;
    }
  }
  // Constructors -

  // Methods +
  template<typename K, typename V, typename H, typename C>
  std::optional<V>
  LocalCache<K, V, H, C>::get(const K& key) {
    Segment& segment = segmentOf(key);
    const TimePoint now = C::now();
    Removals removals;
    std::optional<V> value;
    {
      std::lock_guard<std::mutex> lock(segment.mutex);
      auto iter = segment.entries.find(key);
      if(iter != segment.entries.end()) {
	if(expired(iter->second, now)) {
	  erase(segment, iter, RemovalCause::EXPIRED, removals);
	} else {
	  iter->second.accessed = now;
	  segment.recency.splice(segment.recency.begin(), segment.recency, iter->second.position);
	  value = iter->second.value;
	}
      }
    }
    (value ? _hits : _misses).fetch_add(1, std::memory_order_relaxed);
    notify(removals);
    return value;
  }

  template<typename K, typename V, typename H, typename C>
  std::vector<std::optional<V>>
  LocalCache<K, V, H, C>::getAll(const std::vector<K>& keys) {
    std::vector<std::optional<V>> values;
    values.reserve(keys.size());
    for(const K& key : keys) {
      values.push_back(get(key));
    }
    return values;
  }

  template<typename K, typename V, typename H, typename C>
  void
  LocalCache<K, V, H, C>::put(const K& key, const V& value) {
    put(key, value, _options.expireAfterWrite);
  }

  template<typename K, typename V, typename H, typename C>
  void
  LocalCache<K, V, H, C>::put(const K& key, const V& value, std::chrono::milliseconds ttl) {
    Segment& segment = segmentOf(key);
    const TimePoint now = C::now();
    Removals removals;
    {
      std::lock_guard<std::mutex> lock(segment.mutex);
      invalidate(segment, key);
      store(segment, key, value, now, ttl, removals);
    }
    notify(removals);
  }

  template<typename K, typename V, typename H, typename C>
  bool
  LocalCache<K, V, H, C>::putIfAbsent(const K& key, const V& value) {
    Segment& segment = segmentOf(key);
    const TimePoint now = C::now();
    Removals removals;
    bool put = false;
    {
      std::lock_guard<std::mutex> lock(segment.mutex);
      auto iter = segment.entries.find(key);
      if(iter != segment.entries.end() && expired(iter->second, now)) {
	erase(segment, iter, RemovalCause::EXPIRED, removals);
	iter = segment.entries.end();
      }
      if(iter == segment.entries.end()) {
	invalidate(segment, key);
	store(segment, key, value, now, _options.expireAfterWrite, removals);
	put = true;
      }
    }
    notify(removals);
    return put;
  }

  template<typename K, typename V, typename H, typename C>
  void
  LocalCache<K, V, H, C>::remove(const K& key) {
    Segment& segment = segmentOf(key);
    Removals removals;
    {
      std::lock_guard<std::mutex> lock(segment.mutex);
      invalidate(segment, key);
      auto iter = segment.entries.find(key);
      if(iter != segment.entries.end()) {
	erase(segment, iter, RemovalCause::REMOVED, removals);
      }
    }
    notify(removals);
  }

  template<typename K, typename V, typename H, typename C>
  void
  LocalCache<K, V, H, C>::clear() {
    for(std::size_t i = 0 ; i <= _mask ; ++i) {
      Segment& segment = _segments[i];
      Removals removals;
      {
	std::lock_guard<std::mutex> lock(segment.mutex);
	for(auto& [key, loading] : segment.loading) {
	  loading.invalidated = true;
	}
	if(_options.listener) {
	  removals.reserve(segment.entries.size());
	  for(auto& [key, entry] : segment.entries) {
	    removals.emplace_back(key, std::move(entry.value), RemovalCause::REMOVED);
	  }
	}
	segment.entries.clear();
	segment.recency.clear();
	segment.weight = 0;
      }
      notify(removals);
    }
  }

  template<typename K, typename V, typename H, typename C>
  void
  LocalCache<K, V, H, C>::cleanUp() {
    const TimePoint now = C::now();
    for(std::size_t i = 0 ; i <= _mask ; ++i) {
      Segment& segment = _segments[i];
      Removals removals;
      {
	std::lock_guard<std::mutex> lock(segment.mutex);
	purge(segment, now, segment.recency.size(), removals);
      }
      notify(removals);
    }
  }

  template<typename K, typename V, typename H, typename C>
  std::size_t
  LocalCache<K, V, H, C>::size() const {
    std::size_t res = 0;
    for(std::size_t i = 0 ; i <= _mask ; ++i) {
      std::lock_guard<std::mutex> lock(_segments[i].mutex);
      res += _segments[i].entries.size();
    }
    return res;
  }

  template<typename K, typename V, typename H, typename C>
  CacheStats
  LocalCache<K, V, H, C>::stats() const {
    CacheStats res;
    res.hits = _hits.load(std::memory_order_relaxed);
    res.misses = _misses.load(std::memory_order_relaxed);
    res.loads = _loads.load(std::memory_order_relaxed);
    res.loadFailures = _loadFailures.load(std::memory_order_relaxed);
    res.evictions = _evictions.load(std::memory_order_relaxed);
    return res;
  }

  template<typename K, typename V, typename H, typename C>
  std::size_t
  LocalCache<K, V, H, C>::segments() const {
    return _mask + 1;
  }

  template<typename K, typename V, typename H, typename C>
  V
  LocalCache<K, V, H, C>::load(const K& key, const std::function<V()>& loader) {
    Segment& segment = segmentOf(key);
    Removals removals;
    std::optional<V> value;
    std::shared_future<V> pending;
    std::promise<V> promise;
    {
      std::lock_guard<std::mutex> lock(segment.mutex);
      const TimePoint now = C::now();
      auto iter = segment.entries.find(key);
      if(iter != segment.entries.end()) {
	if(expired(iter->second, now)) {
	  erase(segment, iter, RemovalCause::EXPIRED, removals);
	} else {
	  iter->second.accessed = now;
	  segment.recency.splice(segment.recency.begin(), segment.recency, iter->second.position);
	  value = iter->second.value;
	}
      }
      if(!value) {
	auto loading = segment.loading.find(key);
	if(loading != segment.loading.end()) {
	  pending = loading->second.future;
	} else {
	  segment.loading.emplace(key, Loading{promise.get_future().share(), false});
	}
      }
    }
    (value ? _hits : _misses).fetch_add(1, std::memory_order_relaxed);
    notify(removals);
    if(value) {
      return std::move(*value);
    }
    if(pending.valid()) {
      // Loaded by another thread
      return pending.get();
    }
    try {
      V loaded = loader();
      _loads.fetch_add(1, std::memory_order_relaxed);
      {
	std::lock_guard<std::mutex> lock(segment.mutex);
	auto loading = segment.loading.find(key);
	const bool invalidated = loading->second.invalidated;
	segment.loading.erase(loading);
	if(!invalidated) {
	  store(segment, key, loaded, C::now(), _options.expireAfterWrite, removals);
	}
      }
      promise.set_value(loaded);
      notify(removals);
      return loaded;
    } catch(...) {
      _loadFailures.fetch_add(1, std::memory_order_relaxed);
      {
	std::lock_guard<std::mutex> lock(segment.mutex);
	segment.loading.erase(key);
      }
      promise.set_exception(std::current_exception());
      throw;
    }
  }

  template<typename K, typename V, typename H, typename C>
  typename LocalCache<K, V, H, C>::Segment&
  LocalCache<K, V, H, C>::segmentOf(const K& key) const {
    // Hash mixed (MurmurHash3 finalizer): std::hash of integers is the identity
    std::uint64_t hash = static_cast<std::uint64_t>(_hash(key));
    hash ^= hash >> 33;
    hash *= 0xff51afd7ed558ccdULL;
    hash ^= hash >> 33;
    return _segments[static_cast<std::size_t>(hash) & _mask];
  }

  template<typename K, typename V, typename H, typename C>
  typename LocalCache<K, V, H, C>::TimePoint
  LocalCache<K, V, H, C>::expiration(TimePoint now, std::chrono::milliseconds ttl) {
    if(ttl.count() <= 0) {
      return TimePoint::max();
    }
    const auto delay = std::chrono::duration_cast<typename C::duration>(ttl);
    return (now > TimePoint::max() - delay) ? TimePoint::max() : now + delay;
  }

  template<typename K, typename V, typename H, typename C>
  bool
  LocalCache<K, V, H, C>::expired(const Entry& entry, TimePoint now) const {
    if(entry.expires <= now) {
      return true;
    }
    return _options.expireAfterAccess.count() > 0
      && entry.accessed + std::chrono::duration_cast<typename C::duration>(_options.expireAfterAccess) <= now;
  }

  template<typename K, typename V, typename H, typename C>
  void
  LocalCache<K, V, H, C>::store(Segment& segment, const K& key, const V& value, TimePoint now,
				std::chrono::milliseconds ttl, Removals& removals) {
    const std::size_t weight = _options.weigher ? _options.weigher(key, value) : 1;
    auto iter = segment.entries.find(key);
    if(iter != segment.entries.end()) {
      Entry& entry = iter->second;
      if(_options.listener) {
	removals.emplace_back(key, entry.value, RemovalCause::REPLACED);
      }
      segment.weight -= entry.weight;
      entry.value = value;
      entry.expires = expiration(now, ttl);
      entry.accessed = now;
      entry.weight = weight;
      segment.recency.splice(segment.recency.begin(), segment.recency, entry.position);
    } else {
      iter = segment.entries.try_emplace(key, Entry{value, expiration(now, ttl), now, weight, {}}).first;
      segment.recency.push_front(&iter->first);
      iter->second.position = segment.recency.begin();
    }
    segment.weight += weight;
    // A few expired entries, then the least recently used ones while the segment is full
    purge(segment, now, 4, removals);
    while(!segment.recency.empty()
	  && ((_segmentSize != 0 && segment.entries.size() > _segmentSize)
	      || (_segmentWeight != 0 && segment.weight > _segmentWeight))) {
      erase(segment, segment.entries.find(*segment.recency.back()), RemovalCause::SIZE, removals);
      _evictions.fetch_add(1, std::memory_order_relaxed);
    }
  }

  template<typename K, typename V, typename H, typename C>
  void
  LocalCache<K, V, H, C>::erase(Segment& segment, typename Entries::iterator iter, RemovalCause cause,
				Removals& removals) {
    if(_options.listener) {
      removals.emplace_back(iter->first, std::move(iter->second.value), cause);
    }
    segment.weight -= iter->second.weight;
    segment.recency.erase(iter->second.position);
    segment.entries.erase(iter);
  }

  template<typename K, typename V, typename H, typename C>
  void
  LocalCache<K, V, H, C>::purge(Segment& segment, TimePoint now, std::size_t limit, Removals& removals) {
    std::vector<typename Entries::iterator> expiredEntries;
    std::size_t checked = 0;
    for(auto pos = segment.recency.rbegin() ; pos != segment.recency.rend() && checked < limit ; ++pos, ++checked) {
      auto iter = segment.entries.find(**pos);
      if(expired(iter->second, now)) {
	expiredEntries.push_back(iter);
      }
    }
    for(auto iter : expiredEntries) {
      erase(segment, iter, RemovalCause::EXPIRED, removals);
    }
  }

  template<typename K, typename V, typename H, typename C>
  void
  LocalCache<K, V, H, C>::invalidate(Segment& segment, const K& key) {
    if(!segment.loading.empty()) {
      auto loading = segment.loading.find(key);
      if(loading != segment.loading.end()) {
	loading->second.invalidated = true;
      }
    }
  }

  template<typename K, typename V, typename H, typename C>
  void
  LocalCache<K, V, H, C>::notify(Removals& removals) {
    for(auto& [key, value, cause] : removals) {
      try {
	_options.listener(key, value, cause);
      } catch(...) {
	// Ignored: the cache is consistent
      }
    }
  }
  // Methods -

}  // anch::cache

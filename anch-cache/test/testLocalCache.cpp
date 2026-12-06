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
#include "cache/localCache.hpp"

#include "ut/assert.hpp"
#include "ut/threadErrors.hpp"
#include "ut/unit.hpp"

#include <atomic>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>

using anch::cache::Cache;
using anch::cache::CacheStats;
using anch::cache::LocalCache;
using anch::cache::LocalCacheOptions;
using anch::cache::RemovalCause;

using namespace std::chrono_literals;

namespace {

  /*!
   * Clock of the expiration tests, moved by the tests
   */
  struct ManualClock {
    using duration = std::chrono::steady_clock::duration;
    using rep = duration::rep;
    using period = duration::period;
    using time_point = std::chrono::time_point<ManualClock, duration>;

    /*! Current time */
    static inline std::atomic<rep> ticks{0};

    /*!
     * Current time
     *
     * \return the time
     */
    static time_point now() {
      return time_point(duration(ticks.load()));
    }

    /*!
     * Move the clock
     *
     * \param delay the delay
     */
    static void advance(std::chrono::milliseconds delay) {
      ticks += std::chrono::duration_cast<duration>(delay).count();
    }
  };

  /*! Cache of the expiration tests */
  using ManualCache = LocalCache<std::string, std::string, std::hash<std::string>, ManualClock>;

  /*!
   * Options with a single segment (exact LRU order)
   *
   * \param size the maximum number of entries
   *
   * \return the options
   */
  LocalCacheOptions<std::string, std::string>
  single(std::size_t size = 0) {
    LocalCacheOptions<std::string, std::string> options;
    options.maximumSize = size;
    options.segments = 1;
    return options;
  }

  /*!
   * Check a value of a cache
   *
   * \param cache the cache
   * \param key the key
   * \param expected the expected value, \c std::nullopt when it has to be missing
   */
  void
  expect(Cache<std::string, std::string>& cache, const std::string& key, std::optional<std::string> expected) {
    std::optional<std::string> value = cache.get(key);
    anch::ut::assertThat(value == expected, "Key {}: expected {}, found {}", key, expected.value_or("<none>"),
			 value.value_or("<none>"));
  }

}

void
testBasic() {
  LocalCache<std::string, std::string> local;
  Cache<std::string, std::string>& cache = local;
  expect(cache, "a", std::nullopt);
  cache.put("a", "1");
  cache.put("b", "2");
  expect(cache, "a", "1");
  cache.put("a", "3");
  expect(cache, "a", "3");
  cache.remove("a");
  cache.remove("missing");
  expect(cache, "a", std::nullopt);
  expect(cache, "b", "2");
  anch::ut::assertThat(local.size() == 1, "Unexpected size {}", local.size());
  std::vector<std::optional<std::string>> values = cache.getAll({"b", "a", "b"});
  anch::ut::assertThat(values.size() == 3 && values[0] == "2" && !values[1] && values[2] == "2", "Unexpected getAll");
}

void
testPutIfAbsent() {
  LocalCache<std::string, std::string> cache;
  anch::ut::assertTrue(cache.putIfAbsent("a", "1"), "Missing value has to be put");
  anch::ut::assertTrue(!cache.putIfAbsent("a", "2"), "Present value must not be replaced");
  expect(cache, "a", "1");
}

void
testLru() {
  LocalCache<std::string, std::string> cache(single(3));
  cache.put("a", "1");
  cache.put("b", "2");
  cache.put("c", "3");
  expect(cache, "a", "1");    // b is now the least recently used
  cache.put("d", "4");
  expect(cache, "b", std::nullopt);
  expect(cache, "a", "1");
  expect(cache, "c", "3");
  expect(cache, "d", "4");
  anch::ut::assertThat(cache.stats().evictions == 1, "Unexpected evictions {}", cache.stats().evictions);
  cache.put("c", "5");        // replaced: most recently used, nothing evicted
  cache.put("e", "6");
  expect(cache, "a", std::nullopt);
  expect(cache, "c", "5");
  anch::ut::assertThat(cache.size() == 3, "Unexpected size {}", cache.size());
}

void
testWeight() {
  LocalCacheOptions<std::string, std::string> options = single();
  options.maximumWeight = 10;
  options.weigher = [](const std::string&, const std::string& value) { return value.size(); };
  LocalCache<std::string, std::string> cache(options);
  cache.put("a", "1234");
  cache.put("b", "1234");
  cache.put("c", "12");
  expect(cache, "a", "1234");
  cache.put("d", "123");      // 13 > 10: b evicted
  expect(cache, "b", std::nullopt);
  expect(cache, "a", "1234");
  cache.put("e", "12345678901");  // heavier than the cache: evicted at once, with the others
  expect(cache, "e", std::nullopt);
  bool raised = false;
  try {
    LocalCacheOptions<std::string, std::string> invalid;
    invalid.maximumWeight = 10;
    LocalCache<std::string, std::string> bad(invalid);
  } catch(const std::invalid_argument&) {
    raised = true;
  }
  anch::ut::assertTrue(raised, "maximumWeight without weigher has to be refused");
}

void
testExpireAfterWrite() {
  LocalCacheOptions<std::string, std::string> options = single();
  options.expireAfterWrite = 1000ms;
  ManualCache cache(options);
  cache.put("a", "1");
  cache.put("b", "2", 0ms);
  cache.put("c", "3", 5000ms);
  ManualClock::advance(999ms);
  expect(cache, "a", "1");
  ManualClock::advance(1ms);
  expect(cache, "a", std::nullopt);
  expect(cache, "c", "3");
  ManualClock::advance(10000ms);
  expect(cache, "b", "2");
  expect(cache, "c", std::nullopt);
  anch::ut::assertTrue(cache.putIfAbsent("a", "4"), "Expired value has to be replaced by putIfAbsent");
  cache.put("d", "5");
  ManualClock::advance(1000ms);
  anch::ut::assertThat(cache.size() == 3, "Expired entries are removed on access: size {}", cache.size());
  cache.cleanUp();
  anch::ut::assertThat(cache.size() == 1, "Expired entries have to be removed by cleanUp: size {}", cache.size());
}

void
testExpireAfterAccess() {
  LocalCacheOptions<std::string, std::string> options = single();
  options.expireAfterAccess = 100ms;
  ManualCache cache(options);
  cache.put("a", "1");
  for(int i = 0 ; i < 5 ; ++i) {
    ManualClock::advance(90ms);
    expect(cache, "a", "1");
  }
  ManualClock::advance(100ms);
  expect(cache, "a", std::nullopt);
}

void
testListener() {
  std::vector<std::tuple<std::string, std::string, RemovalCause>> removals;
  LocalCacheOptions<std::string, std::string> options = single(2);
  options.expireAfterWrite = 100ms;
  options.listener = [&removals](const std::string& key, const std::string& value, RemovalCause cause) {
    removals.emplace_back(key, value, cause);
    throw std::runtime_error("ignored");
  };
  ManualCache cache(options);
  cache.put("a", "1");
  cache.put("a", "2");
  cache.put("b", "3");
  cache.put("c", "4");
  cache.remove("b");
  ManualClock::advance(100ms);
  expect(cache, "c", std::nullopt);
  cache.put("d", "5");
  cache.clear();
  const std::vector<std::tuple<std::string, std::string, RemovalCause>> expected = {
    {"a", "1", RemovalCause::REPLACED},
    {"a", "2", RemovalCause::SIZE},
    {"b", "3", RemovalCause::REMOVED},
    {"c", "4", RemovalCause::EXPIRED},
    {"d", "5", RemovalCause::REMOVED}
  };
  anch::ut::assertThat(removals == expected, "Unexpected removals ({} notified)", removals.size());
  anch::ut::assertThat(cache.size() == 0, "Unexpected size after clear {}", cache.size());
}

void
testStats() {
  LocalCache<std::string, std::string> cache;
  cache.put("a", "1");
  cache.get("a");
  cache.get("a");
  cache.get("a");
  cache.get("b");
  CacheStats stats = cache.stats();
  anch::ut::assertThat(stats.hits == 3 && stats.misses == 1, "Unexpected stats {} / {}", stats.hits, stats.misses);
  anch::ut::assertThat(stats.hitRate() == 0.75, "Unexpected hit rate {}", stats.hitRate());
}

void
testGetOrLoad() {
  LocalCache<std::string, std::string> local;
  Cache<std::string, std::string>& cache = local;
  int calls = 0;
  const auto loader = [&calls]() { ++calls; return std::string("loaded"); };
  std::string value = cache.getOrLoad("a", loader);
  anch::ut::assertThat(value == "loaded", "Unexpected value {}", value);
  value = cache.getOrLoad("a", loader);
  anch::ut::assertThat(value == "loaded" && calls == 1, "Value has to be loaded once: {} calls", calls);
  bool raised = false;
  try {
    cache.getOrLoad("b", []() -> std::string { throw std::runtime_error("source error"); });
  } catch(const std::runtime_error&) {
    raised = true;
  }
  anch::ut::assertTrue(raised, "Loader exception has to be raised");
  expect(cache, "b", std::nullopt);
  value = cache.getOrLoad("b", loader);
  anch::ut::assertThat(value == "loaded", "Key has to be loaded again after a failure: {}", value);
  CacheStats stats = local.stats();
  anch::ut::assertThat(stats.loads == 2 && stats.loadFailures == 1, "Unexpected load stats {} / {}", stats.loads,
		       stats.loadFailures);
}

void
testSingleFlight() {
  LocalCache<std::string, std::string> cache;
  std::atomic<int> calls{0};
  std::atomic<int> started{0};
  anch::ut::ThreadErrors errors;
  std::vector<std::thread> threads;
  for(int i = 0 ; i < 8 ; ++i) {
    threads.emplace_back(errors.wrap([&cache, &calls, &started]() {
      ++started;
      std::string value = cache.getOrLoad("key", [&calls, &started]() {
	++calls;
	while(started.load() < 8) {
	  std::this_thread::yield();
	}
	std::this_thread::sleep_for(50ms);
	return std::string("value");
      });
      anch::ut::assertThat(value == "value", "Unexpected value {}", value);
    }));
  }
  for(std::thread& thread : threads) {
    thread.join();
  }
  errors.rethrow();
  anch::ut::assertThat(calls.load() == 1, "Key has to be loaded once: {} loads", calls.load());
  // Failure shared by waiting threads
  std::atomic<int> failures{0};
  started = 0;
  threads.clear();
  for(int i = 0 ; i < 4 ; ++i) {
    threads.emplace_back(errors.wrap([&cache, &failures, &started]() {
      ++started;
      try {
	cache.getOrLoad("failure", [&started]() -> std::string {
	  while(started.load() < 4) {
	    std::this_thread::yield();
	  }
	  std::this_thread::sleep_for(50ms);
	  throw std::runtime_error("source error");
	});
      } catch(const std::runtime_error&) {
	++failures;
      }
    }));
  }
  for(std::thread& thread : threads) {
    thread.join();
  }
  errors.rethrow();
  anch::ut::assertThat(failures.load() == 4, "Every request has to fail: {} failures", failures.load());
}

void
testInvalidatedLoad() {
  LocalCache<std::string, std::string> cache;
  std::string value = cache.getOrLoad("a", [&cache]() {
    cache.put("a", "new");
    return std::string("old");
  });
  anch::ut::assertThat(value == "old", "Loaded value has to be returned: {}", value);
  expect(cache, "a", "new");
  value = cache.getOrLoad("b", [&cache]() {
    cache.remove("b");
    return std::string("old");
  });
  expect(cache, "b", std::nullopt);
}

void
testSegments() {
  LocalCacheOptions<std::string, std::string> options;
  options.segments = 3;
  anch::ut::assertThat(LocalCache<std::string, std::string>(options).segments() == 4, "Segments: power of 2");
  options.segments = 0;
  options.maximumSize = 20;
  anch::ut::assertThat(LocalCache<std::string, std::string>(options).segments() == 1,
		       "Small caches have a single segment");
  options.maximumSize = 0;
  const std::size_t segments = LocalCache<std::string, std::string>(options).segments();
  anch::ut::assertThat(segments >= 2 && std::has_single_bit(segments), "Unexpected segments {}", segments);
}

void
testConcurrent() {
  LocalCacheOptions<int, std::shared_ptr<const std::string>> options;
  options.maximumSize = 256;
  options.segments = 8;
  LocalCache<int, std::shared_ptr<const std::string>> cache(options);
  anch::ut::ThreadErrors errors;
  std::vector<std::thread> threads;
  for(int t = 0 ; t < 8 ; ++t) {
    threads.emplace_back(errors.wrap([&cache, t]() {
      for(int i = 0 ; i < 20000 ; ++i) {
	const int key = (i * 7919 + t * 104729) % 1000;
	switch(i % 4) {
	case 0:
	  cache.put(key, std::make_shared<const std::string>(std::to_string(key)));
	  break;
	case 1:
	  cache.remove(key);
	  break;
	default: {
	  std::shared_ptr<const std::string> value = cache.getOrLoad(key, [key]() {
	    return std::make_shared<const std::string>(std::to_string(key));
	  });
	  anch::ut::assertThat(*value == std::to_string(key), "Key {}: unexpected value {}", key, *value);
	}
	}
      }
    }));
  }
  for(std::thread& thread : threads) {
    thread.join();
  }
  errors.rethrow();
  anch::ut::assertThat(cache.size() <= 256, "Unexpected size {}", cache.size());
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH local cache tests")
    .description("Test AnCH local cache: LRU, weights, expirations, listener, loads")
    .add("local-basic", testBasic)
    .add("local-put-if-absent", testPutIfAbsent)
    .add("local-lru", testLru)
    .add("local-weight", testWeight)
    .add("local-expire-after-write", testExpireAfterWrite)
    .add("local-expire-after-access", testExpireAfterAccess)
    .add("local-listener", testListener)
    .add("local-stats", testStats)
    .add("local-get-or-load", testGetOrLoad)
    .add("local-single-flight", testSingleFlight)
    .add("local-invalidated-load", testInvalidatedLoad)
    .add("local-segments", testSegments)
    .add("local-concurrent", testConcurrent)
    ;
}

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
// Integration tests of the Redis cache driver with a running server: ANCH_TEST_REDIS_CACHE_URL (redis:// or rediss://
// with the certificates of cmake/tls-certificates.sh in ANCH_TEST_REDIS_CACHE_TLS_DIR).
#include "cache/cacheException.hpp"
#include "cache/remoteCache.hpp"
#include "cache/storeFactory.hpp"
#include "codec/text.hpp"

#include "ut/assert.hpp"
#include "ut/threadErrors.hpp"
#include "ut/unit.hpp"

#include <cstdlib>
#include <thread>

#include <unistd.h>

using anch::cache::CacheException;
using anch::cache::RemoteCache;
using anch::cache::Store;
using anch::cache::StoreConfiguration;
using anch::cache::StoreFactory;

using namespace std::chrono_literals;

namespace {

  /*! Text cache */
  using TextCache = RemoteCache<std::string, std::string, anch::codec::Text>;

  /*!
   * Environment variable or default value
   *
   * \param name the variable name
   * \param defaultValue the default value
   *
   * \return the value
   */
  std::string
  env(const char* name, const char* defaultValue) {
    const char* value = std::getenv(name);
    return (value == NULL) ? defaultValue : value;
  }

  /*!
   * Test server URL
   *
   * \return the URL
   */
  std::string
  url() {
    return env("ANCH_TEST_REDIS_CACHE_URL", "redis://localhost:6379");
  }

  /*!
   * TLS test file (created by cmake/tls-certificates.sh)
   *
   * \param file the file name
   *
   * \return the file path
   */
  std::string
  tlsFile(std::string_view file) {
    return env("ANCH_TEST_REDIS_CACHE_TLS_DIR", "/etc/valkey/tls") + '/' + std::string(file);
  }

  /*!
   * Create a Redis store (driver library loaded by the factory): test server URL and its authority by default
   *
   * \param parameters the parameters
   *
   * \return the store
   */
  std::shared_ptr<Store>
  store(std::map<std::string, std::string, std::less<>> parameters = {}) {
    StoreConfiguration config;
    config.name = "test";
    config.driver = "redis";
    config.parameters = std::move(parameters);
    config.parameters.emplace("url", url());
    if(config.parameters.at("url").starts_with("rediss://") && !config.parameters.contains("tls-verify")) {
      config.parameters.emplace("tls-ca", tlsFile("ca.pem"));
    }
    return StoreFactory::create(config);
  }

  /*!
   * Name unique to the test process (tests run in parallel on the same server)
   *
   * \param name the name
   *
   * \return the unique name
   */
  std::string
  unique(std::string_view name) {
    return "anch-test-" + std::to_string(::getpid()) + '-' + std::string(name);
  }

  /*!
   * Expect a cache exception
   *
   * \param function the function which has to raise it
   * \param what what is tested
   */
  template<typename F>
  void
  expectError(F function, std::string_view what) {
    bool raised = false;
    try {
      function();
    } catch(const CacheException&) {
      raised = true;
    }
    anch::ut::assertThat(raised, "{} should raise an exception", what);
  }

  /*!
   * Put and get a value
   *
   * \param redis the store
   * \param name the cache name
   */
  void
  roundTrip(const std::shared_ptr<Store>& redis, std::string_view name) {
    TextCache cache(redis, unique(name));
    cache.put("key", "secret", 60s);
    const std::optional<std::string> value = cache.get("key");
    anch::ut::assertThat(value == "secret", "Unexpected value {}", value.value_or("<none>"));
    cache.remove("key");
  }

}

void
testBasic() {
  std::shared_ptr<Store> redis = store();
  anch::ut::assertTrue(redis->failures() == anch::cache::Failures::THROW, "Redis raises exceptions by default");
  TextCache cache(redis, unique("basic"));
  anch::ut::assertTrue(!cache.get("a"), "Missing value");
  cache.put("a", "alice");
  anch::ut::assertThat(cache.get("a") == "alice", "Unexpected value {}", cache.get("a").value_or("<none>"));
  cache.put("a", "anna", 60s);
  anch::ut::assertTrue(cache.get("a") == "anna", "Replaced value");
  anch::ut::assertTrue(!cache.putIfAbsent("a", "other"), "Present value must not be replaced");
  cache.remove("a");
  cache.remove("a");
  anch::ut::assertTrue(!cache.get("a"), "Removed value");
  anch::ut::assertTrue(cache.putIfAbsent("a", "added"), "Missing value has to be added");
  anch::ut::assertTrue(cache.get("a") == "added", "Added value");
  cache.remove("a");
}

void
testTtl() {
  TextCache cache(store({{"ttl", "200"}}), unique("ttl"));
  cache.put("default", "1");
  cache.put("long", "2", 60s);
  cache.put("unlimited", "3", 0ms);
  anch::ut::assertTrue(cache.putIfAbsent("absent", "4"), "Missing value has to be added");
  anch::ut::assertTrue(cache.get("default") == "1", "Value before its expiration");
  std::this_thread::sleep_for(500ms);
  anch::ut::assertTrue(!cache.get("default"), "Value has to expire with the store time to live");
  anch::ut::assertTrue(!cache.get("absent"), "Added value has to expire with the store time to live");
  anch::ut::assertTrue(cache.get("long") == "2", "Value with its own time to live");
  anch::ut::assertTrue(cache.get("unlimited") == "3", "Value without limit");
  cache.remove("long");
  cache.remove("unlimited");
}

void
testGetAll() {
  TextCache cache(store(), unique("all"));
  std::vector<std::string> keys;
  for(int i = 0 ; i < 20 ; ++i) {
    keys.push_back(std::to_string(i));
    if(i % 2 == 0) {
      cache.put(keys.back(), "value-" + keys.back(), 60s);
    }
  }
  std::vector<std::optional<std::string>> values = cache.getAll(keys);
  anch::ut::assertThat(values.size() == 20, "Unexpected values count {}", values.size());
  for(std::size_t i = 0 ; i < keys.size() ; ++i) {
    if(i % 2 == 0) {
      anch::ut::assertThat(values[i] == "value-" + keys[i], "Unexpected value of {}", keys[i]);
      cache.remove(keys[i]);
    } else {
      anch::ut::assertThat(!values[i], "Unexpected value of {}", keys[i]);
    }
  }
  anch::ut::assertTrue(cache.getAll({}).empty(), "getAll without key");
}

void
testBinary() {
  std::shared_ptr<Store> redis = store();
  const std::string key = unique("binary");
  const std::string value("a\r\n$3\r\n\0b", 10);
  redis->set(key, value, 60s);
  anch::ut::assertTrue(redis->get(key) == value, "Binary value");
  std::string large(2 * 1024 * 1024, 'x');
  for(std::size_t i = 0 ; i < large.size() ; i += 7) {
    large[i] = static_cast<char>('a' + i % 26);
  }
  redis->set(key, large, 60s);
  anch::ut::assertTrue(redis->get(key) == large, "Large value");
  redis->remove(key);
}

void
testKeyPrefix() {
  std::shared_ptr<Store> prefixed = store({{"key-prefix", unique("prefix") + ':'}});
  std::shared_ptr<Store> plain = store();
  prefixed->set("key", "value", 60s);
  anch::ut::assertTrue(plain->get(unique("prefix") + ":key") == "value", "Key has to be prefixed");
  anch::ut::assertTrue(prefixed->get("key") == "value", "Prefixed key");
  prefixed->remove("key");
  anch::ut::assertTrue(!plain->get(unique("prefix") + ":key"), "Prefixed key removed");
}

void
testDatabase() {
  std::string base = url();
  const std::size_t slash = base.find('/', base.find("//") + 2);
  if(slash != std::string::npos) {
    base = base.substr(0, slash);
  }
  std::shared_ptr<Store> first = store({{"url", base + "/1"}});
  std::shared_ptr<Store> zero = store({{"url", base + "/0"}});
  const std::string key = unique("database");
  first->set(key, "one", 60s);
  anch::ut::assertTrue(first->get(key) == "one", "Value of database 1");
  anch::ut::assertTrue(!zero->get(key), "Databases have to be separated");
  first->remove(key);
}

void
testUnavailable() {
  TextCache strict(store({{"url", "redis://localhost:1"}}), unique("unavailable"));
  expectError([&strict]() { strict.get("a"); }, "Unavailable server");
  TextCache lenient(store({{"url", "redis://localhost:1"}, {"failures", "miss"}}), unique("unavailable"));
  anch::ut::assertTrue(!lenient.get("a"), "Unavailable server with failures=miss: missing value");
  lenient.put("a", "1");
  expectError([]() { store({{"url", "http://localhost"}}); }, "Invalid URL");
  expectError([]() { store({{"pool", "0"}}); }, "Invalid pool");
  expectError([]() { store({{"url", "redis://localhost:6379"}, {"tls-verify", "false"}}); },
	      "TLS parameter with a redis URL");
}

void
testConcurrent() {
  TextCache cache(store({{"pool", "2"}}), unique("concurrent"));
  anch::ut::ThreadErrors errors;
  std::vector<std::thread> threads;
  for(int t = 0 ; t < 8 ; ++t) {
    threads.emplace_back(errors.wrap([&cache, t]() {
      for(int i = 0 ; i < 300 ; ++i) {
	const std::string key = std::to_string(t) + '-' + std::to_string(i % 20);
	cache.put(key, key, 60s);
	const std::optional<std::string> value = cache.get(key);
	anch::ut::assertThat(value == key, "Key {}: unexpected value {}", key, value.value_or("<none>"));
      }
    }));
  }
  for(std::thread& thread : threads) {
    thread.join();
  }
  errors.rethrow();
}

void
testTls() {
  roundTrip(store(), "tls");
  roundTrip(store({{"tls-cert", tlsFile("client.pem")}, {"tls-key", tlsFile("client.key")}}), "tls-client");
  roundTrip(store({{"tls-verify", "false"}}), "tls-unverified");
  expectError([]() { TextCache(store({{"tls-ca", tlsFile("other-ca.pem")}}), "tls").get("key"); },
	      "Server certificate of another authority");
  std::string address = url();
  const std::size_t host = address.find("localhost");
  anch::ut::assertThat(host != std::string::npos, "TLS test URL host has to be localhost: {}", address);
  address.replace(host, 9, "127.0.0.1");
  expectError([&address]() { TextCache(store({{"url", address}}), "tls").get("key"); },
	      "Address which is not in the server certificate");
  expectError([]() { store({{"tls-ca", tlsFile("missing.pem")}}); }, "Missing authority file");
  expectError([]() { store({{"tls-cert", tlsFile("client.pem")}}); }, "Certificate without key");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH Redis cache tests")
    .description("Test AnCH cache Redis driver with a running server")
    .add("redis-basic", testBasic)
    .add("redis-ttl", testTtl)
    .add("redis-get-all", testGetAll)
    .add("redis-binary", testBinary)
    .add("redis-key-prefix", testKeyPrefix)
    .add("redis-database", testDatabase)
    .add("redis-unavailable", testUnavailable)
    .add("redis-concurrent", testConcurrent)
    .add("redis-tls", testTls)
    ;
}

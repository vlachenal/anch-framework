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
// Integration tests of the memcached driver with running servers: ANCH_TEST_MEMCACHED_SERVERS (two servers,
// localhost:11211,localhost:11212 by default), ANCH_TEST_MEMCACHED_AUTH_SERVER (memcached -Y, user anch and password
// anch), ANCH_TEST_MEMCACHED_TLS_SERVER (memcached -Z, certificates of cmake/tls-certificates.sh in
// ANCH_TEST_MEMCACHED_TLS_DIR).
#include "cache/cacheException.hpp"
#include "cache/remoteCache.hpp"
#include "cache/storeFactory.hpp"
#include "codec/text.hpp"

#include "ut/assert.hpp"
#include "ut/threadErrors.hpp"
#include "ut/unit.hpp"

#include <atomic>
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
   * Test servers
   *
   * \return the servers
   */
  std::string
  servers() {
    return env("ANCH_TEST_MEMCACHED_SERVERS", "localhost:11211,localhost:11212");
  }

  /*!
   * First test server
   *
   * \return the server
   */
  std::string
  firstServer() {
    const std::string all = servers();
    return all.substr(0, all.find(','));
  }

  /*!
   * Create a memcached store (driver library loaded by the factory)
   *
   * \param parameters the parameters (servers: first test server by default)
   *
   * \return the store
   */
  std::shared_ptr<Store>
  store(std::map<std::string, std::string, std::less<>> parameters = {}) {
    StoreConfiguration config;
    config.name = "test";
    config.driver = "memcached";
    config.parameters = std::move(parameters);
    config.parameters.emplace("servers", firstServer());
    return StoreFactory::create(config);
  }

  /*!
   * Name unique to the test process (tests run in parallel on the same servers)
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
   * TLS test file (created by cmake/tls-certificates.sh)
   *
   * \param file the file name
   *
   * \return the file path
   */
  std::string
  tlsFile(std::string_view file) {
    return env("ANCH_TEST_MEMCACHED_TLS_DIR", "/etc/memcached/tls") + '/' + std::string(file);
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
   * \param memcached the store
   * \param name the cache name
   */
  void
  roundTrip(const std::shared_ptr<Store>& memcached, std::string_view name) {
    TextCache cache(memcached, unique(name));
    cache.put("key", "secret", 60s);
    const std::optional<std::string> value = cache.get("key");
    anch::ut::assertThat(value == "secret", "Unexpected value {}", value.value_or("<none>"));
    cache.remove("key");
  }

}

void
testBasic() {
  TextCache cache(store({{"failures", "throw"}}), unique("basic"));
  anch::ut::assertTrue(!cache.get("a"), "Missing value");
  cache.put("a", "alice", 60s);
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
  TextCache cache(store({{"failures", "throw"}, {"ttl", "1000"}}), unique("ttl"));
  cache.put("default", "1");
  cache.put("long", "2", 60s);
  anch::ut::assertTrue(cache.get("default") == "1", "Value before its expiration");
  std::this_thread::sleep_for(2100ms);
  anch::ut::assertTrue(!cache.get("default"), "Value has to expire with the store time to live");
  anch::ut::assertTrue(cache.get("long") == "2", "Value with its own time to live");
  cache.remove("long");
}

void
testGetAll() {
  StoreConfiguration config;
  config.name = "test";
  config.driver = "memcached";
  config.parameters = {{"servers", servers()}, {"failures", "throw"}};
  TextCache cache(StoreFactory::create(config), unique("all"));
  std::vector<std::string> keys;
  for(int i = 0 ; i < 40 ; ++i) {
    keys.push_back(std::to_string(i));
    if(i % 2 == 0) {
      cache.put(keys.back(), "value-" + keys.back(), 60s);
    }
  }
  std::vector<std::optional<std::string>> values = cache.getAll(keys);
  anch::ut::assertThat(values.size() == 40, "Unexpected values count {}", values.size());
  for(int i = 0 ; i < 40 ; ++i) {
    const std::size_t index = static_cast<std::size_t>(i);
    if(i % 2 == 0) {
      anch::ut::assertThat(values[index] == "value-" + keys[index], "Unexpected value of {}", keys[index]);
      cache.remove(keys[index]);
    } else {
      anch::ut::assertThat(!values[index], "Unexpected value of {}", keys[index]);
    }
  }
}

void
testBinary() {
  std::shared_ptr<Store> memcached = store({{"failures", "throw"}});
  const std::string key = unique("binary");
  const std::string value("a\r\nEN\r\n\0b", 10);
  memcached->set(key, value, 60s);
  anch::ut::assertTrue(memcached->get(key) == value, "Binary value");
  std::string large(512 * 1024, 'x');
  for(std::size_t i = 0 ; i < large.size() ; i += 7) {
    large[i] = static_cast<char>('a' + i % 26);
  }
  memcached->set(key, large, 60s);
  anch::ut::assertTrue(memcached->get(key) == large, "Large value");
  memcached->remove(key);
}

void
testKeys() {
  TextCache cache(store({{"failures", "throw"}}), unique("keys"));
  const std::string longKey(300, 'k');
  const std::string otherKey = std::string(299, 'k') + 'l';
  cache.put(longKey, "long", 60s);
  cache.put(otherKey, "other", 60s);
  cache.put("john doe", "spaces", 60s);
  anch::ut::assertTrue(cache.get(longKey) == "long", "Long key");
  anch::ut::assertTrue(cache.get(otherKey) == "other", "Long keys must not collide");
  anch::ut::assertTrue(cache.get("john doe") == "spaces", "Key with spaces");
  cache.remove(longKey);
  cache.remove(otherKey);
  cache.remove("john doe");
}

void
testServers() {
  const std::string all = servers();
  const std::string second = all.substr(all.find(',') + 1);
  anch::ut::assertThat(all.find(',') != std::string::npos, "Two test servers are needed: {}", all);
  StoreConfiguration config;
  config.name = "test";
  config.driver = "memcached";
  config.parameters = {{"servers", all}, {"failures", "throw"}};
  const std::string name = unique("servers");
  TextCache both(StoreFactory::create(config), name);
  for(int i = 0 ; i < 100 ; ++i) {
    both.put(std::to_string(i), "v", 60s);
  }
  TextCache first(store({{"failures", "throw"}}), name);
  TextCache last(store({{"failures", "throw"}, {"servers", second}}), name);
  // store() sets servers only when it is not given: 'last' uses the second server
  int onFirst = 0;
  int onSecond = 0;
  for(int i = 0 ; i < 100 ; ++i) {
    onFirst += first.get(std::to_string(i)) ? 1 : 0;
    onSecond += last.get(std::to_string(i)) ? 1 : 0;
    both.remove(std::to_string(i));
  }
  anch::ut::assertThat(onFirst > 10 && onSecond > 10 && onFirst + onSecond == 100,
		       "Keys have to be spread on servers: {} and {}", onFirst, onSecond);
}

void
testUnavailable() {
  // Port 1: connection refused
  TextCache cache(store({{"servers", "localhost:1"}, {"retry-delay", "60000"}}), unique("unavailable"));
  anch::ut::assertTrue(!cache.get("a"), "Unavailable server: missing value");
  cache.put("a", "1");
  anch::ut::assertTrue(!cache.putIfAbsent("a", "1"), "Unavailable server: nothing put");
  TextCache strict(store({{"servers", "localhost:1"}, {"failures", "throw"}}), unique("unavailable"));
  expectError([&strict]() { strict.get("a"); }, "Unavailable server with failures=throw");
  expectError([&strict]() { strict.get("a"); }, "Server during its retry delay");
  expectError([]() { store({{"servers", "localhost:abc"}}); }, "Invalid server");
  expectError([]() { store({{"pool", "0"}}); }, "Invalid pool");
  expectError([]() { store({{"user", "anch"}}); }, "User without password");
}

void
testConcurrent() {
  TextCache cache(store({{"failures", "throw"}, {"pool", "2"}}), unique("concurrent"));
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
testAuth() {
  const std::string server = env("ANCH_TEST_MEMCACHED_AUTH_SERVER", "localhost:11213");
  roundTrip(store({{"servers", server}, {"user", "anch"}, {"password", "anch"}, {"failures", "throw"}}), "auth");
  expectError([&server]() {
    TextCache cache(store({{"servers", server}, {"user", "anch"}, {"password", "wrong"}, {"failures", "throw"}}),
		    unique("auth"));
    cache.get("key");
  }, "Wrong password");
  expectError([&server]() {
    TextCache cache(store({{"servers", server}, {"failures", "throw"}}), unique("auth"));
    cache.get("key");
  }, "Without authentication");
}

void
testTls() {
  const std::string server = env("ANCH_TEST_MEMCACHED_TLS_SERVER", "localhost:11214");
  roundTrip(store({{"servers", server}, {"tls", "true"}, {"tls-ca", tlsFile("ca.pem")}, {"failures", "throw"}}),
	    "tls");
  roundTrip(store({{"servers", server}, {"tls", "true"}, {"tls-ca", tlsFile("ca.pem")}, {"failures", "throw"},
		   {"tls-cert", tlsFile("client.pem")}, {"tls-key", tlsFile("client.key")}}), "tls-client");
  roundTrip(store({{"servers", server}, {"tls", "true"}, {"tls-verify", "false"}, {"failures", "throw"}}),
	    "tls-unverified");
  expectError([&server]() {
    TextCache cache(store({{"servers", server}, {"tls", "true"}, {"tls-ca", tlsFile("other-ca.pem")},
			   {"failures", "throw"}}), unique("tls"));
    cache.get("key");
  }, "Server certificate of another authority");
  std::string address = server;
  address.replace(0, address.find(':'), "127.0.0.1");
  expectError([&address]() {
    TextCache cache(store({{"servers", address}, {"tls", "true"}, {"tls-ca", tlsFile("ca.pem")},
			   {"failures", "throw"}}), unique("tls"));
    cache.get("key");
  }, "Address which is not in the server certificate");
}

void
testTlsConfiguration() {
  expectError([]() { store({{"tls-ca", tlsFile("ca.pem")}}); }, "TLS parameter without tls=true");
  expectError([]() { store({{"tls", "maybe"}}); }, "Invalid tls");
  expectError([]() { store({{"tls", "true"}, {"tls-ca", tlsFile("missing.pem")}}); }, "Missing authority file");
  expectError([]() { store({{"tls", "true"}, {"tls-cert", tlsFile("client.pem")}}); }, "Certificate without key");
  expectError([]() { store({{"tls", "true"}, {"tls-key-password", "anch"}}); }, "Key password without key");
  expectError([]() { store({{"tls", "true"}, {"tls-verify", "maybe"}}); }, "Invalid tls-verify");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH memcached tests")
    .description("Test AnCH cache memcached driver with running servers")
    .add("memcached-basic", testBasic)
    .add("memcached-ttl", testTtl)
    .add("memcached-get-all", testGetAll)
    .add("memcached-binary", testBinary)
    .add("memcached-keys", testKeys)
    .add("memcached-servers", testServers)
    .add("memcached-unavailable", testUnavailable)
    .add("memcached-concurrent", testConcurrent)
    .add("memcached-auth", testAuth)
    .add("memcached-tls", testTls)
    .add("memcached-tls-configuration", testTlsConfiguration)
    ;
}

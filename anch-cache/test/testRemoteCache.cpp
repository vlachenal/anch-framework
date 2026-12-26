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
#include "cache/cacheException.hpp"
#include "cache/memoryStore.hpp"
#include "cache/remoteCache.hpp"
#include "cache/storeFactory.hpp"
#include "codec/text.hpp"

#include "ut/assert.hpp"
#include "ut/threadErrors.hpp"
#include "ut/unit.hpp"

#include <atomic>
#include <thread>

using anch::cache::CacheException;
using anch::cache::Failures;
using anch::cache::MemoryStore;
using anch::cache::RemoteCache;
using anch::cache::Store;
using anch::cache::StoreConfiguration;
using anch::cache::StoreFactory;

using namespace std::chrono_literals;

namespace {

  /*!
   * Integers codec of the tests: invalid texts are refused
   */
  struct IntCodec {
    static std::string_view mediaType() noexcept {
      return "text/x-integer";
    }

    static void serialize(const int& value, std::ostream& out) {
      out << value;
    }

    static void deserialize(int& value, std::istream& input) {
      if(!(input >> value) || input.peek() != std::char_traits<char>::eof()) {
	throw std::invalid_argument("not an integer");
      }
    }
  };

  /*!
   * Store whose server is down
   */
  class FailingStore: public Store {
  public:
    explicit FailingStore(const StoreConfiguration& configuration): Store(configuration, Failures::MISS) {
    }

    std::optional<std::string> get(std::string_view) override {
      throw CacheException("server down");
    }

    void set(std::string_view, std::string_view, std::chrono::milliseconds) override {
      throw CacheException("server down");
    }

    bool add(std::string_view, std::string_view, std::chrono::milliseconds) override {
      throw CacheException("server down");
    }

    void remove(std::string_view) override {
      throw CacheException("server down");
    }
  };

  /*!
   * Store configuration
   *
   * \param parameters the parameters
   *
   * \return the configuration
   */
  StoreConfiguration
  configuration(std::map<std::string, std::string, std::less<>> parameters = {}) {
    StoreConfiguration config;
    config.name = "test";
    config.driver = "memory";
    config.parameters = std::move(parameters);
    return config;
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

}

void
testBasic() {
  auto store = std::make_shared<MemoryStore>(configuration());
  RemoteCache<std::string, std::string, anch::codec::Text> cache(store, "users");
  anch::cache::Cache<std::string, std::string>& api = cache;
  anch::ut::assertTrue(!api.get("a"), "Missing value");
  api.put("a", "alice");
  anch::ut::assertThat(api.get("a") == "alice", "Unexpected value {}", api.get("a").value_or("<none>"));
  anch::ut::assertThat(cache.keyOf("a") == "users:a", "Unexpected key {}", cache.keyOf("a"));
  anch::ut::assertThat(store->get("users:a") == "alice", "Value has to be stored under users:a");
  api.remove("a");
  anch::ut::assertTrue(!api.get("a"), "Removed value");
}

void
testKeys() {
  auto store = std::make_shared<MemoryStore>(configuration());
  RemoteCache<int, int, IntCodec> cache(store, "numbers");
  anch::ut::assertThat(cache.keyOf(42) == "numbers:42", "Unexpected key {}", cache.keyOf(42));
  cache.put(1, 10);
  cache.put(3, 30);
  std::vector<std::optional<int>> values = cache.getAll({3, 2, 1});
  anch::ut::assertThat(values.size() == 3 && values[0] == 30 && !values[1] && values[2] == 10, "Unexpected getAll");
}

void
testTtl() {
  auto store = std::make_shared<MemoryStore>(configuration({{"ttl", "50"}}));
  RemoteCache<std::string, std::string, anch::codec::Text> cache(store, "ttl");
  cache.put("default", "1");
  cache.put("unlimited", "2", 0ms);
  cache.put("long", "3", 10s);
  std::this_thread::sleep_for(120ms);
  anch::ut::assertTrue(!cache.get("default"), "Value has to expire with the store time to live");
  anch::ut::assertTrue(cache.get("unlimited") == "2", "Value without limit");
  anch::ut::assertTrue(cache.get("long") == "3", "Value with its own time to live");
}

void
testPutIfAbsent() {
  auto store = std::make_shared<MemoryStore>(configuration());
  RemoteCache<std::string, std::string, anch::codec::Text> cache(store, "absent");
  anch::ut::assertTrue(cache.putIfAbsent("a", "1"), "Missing value has to be put");
  anch::ut::assertTrue(!cache.putIfAbsent("a", "2"), "Present value must not be replaced");
  anch::ut::assertTrue(cache.get("a") == "1", "First value kept");
}

void
testInvalidValue() {
  auto store = std::make_shared<MemoryStore>(configuration());
  RemoteCache<int, int, IntCodec> cache(store, "numbers");
  store->set("numbers:1", "not a number", 0ms);
  anch::ut::assertTrue(!cache.get(1), "Unreadable value is a missing value");
  anch::ut::assertTrue(!store->get("numbers:1"), "Unreadable value has to be removed");
}

void
testFailures() {
  auto failing = std::make_shared<FailingStore>(configuration());
  RemoteCache<std::string, std::string, anch::codec::Text> cache(failing, "down");
  anch::ut::assertTrue(!cache.get("a"), "Failed read is a missing value");
  cache.put("a", "1");
  cache.remove("a");
  anch::ut::assertTrue(!cache.putIfAbsent("a", "1"), "Failed putIfAbsent puts nothing");
  std::vector<std::optional<std::string>> values = cache.getAll({"a", "b"});
  anch::ut::assertTrue(values.size() == 2 && !values[0] && !values[1], "Failed getAll: missing values");
  std::string loaded = cache.getOrLoad("a", []() { return std::string("source"); });
  anch::ut::assertThat(loaded == "source", "Value has to be loaded when the store fails: {}", loaded);
  auto throwing = std::make_shared<FailingStore>(configuration({{"failures", "throw"}}));
  RemoteCache<std::string, std::string, anch::codec::Text> strict(throwing, "down");
  expectError([&strict]() { strict.get("a"); }, "get with failures=throw");
  expectError([&strict]() { strict.put("a", "1"); }, "put with failures=throw");
  expectError([]() { MemoryStore store(configuration({{"failures", "maybe"}})); }, "Invalid failures");
  expectError([]() { MemoryStore store(configuration({{"ttl", "-1"}})); }, "Invalid ttl");
  expectError([]() { RemoteCache<std::string, std::string, anch::codec::Text> none(nullptr, "none"); }, "No store");
}

void
testGetOrLoad() {
  auto store = std::make_shared<MemoryStore>(configuration());
  RemoteCache<std::string, std::string, anch::codec::Text> cache(store, "load");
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
  anch::ut::assertThat(calls.load() == 1, "Key has to be loaded once in the process: {} loads", calls.load());
  anch::ut::assertTrue(store->get("load:key") == "value", "Loaded value has to be stored");
}

void
testFactory() {
  StoreFactory factory;
  factory.add(configuration({{"instance", "factory"}}));
  std::shared_ptr<Store> store = factory.store("test");
  anch::ut::assertTrue(store == factory.store("test"), "Store has to be created once by the factory");
  anch::ut::assertTrue(store->failures() == Failures::THROW, "Memory store raises exceptions by default");
  expectError([&factory]() { factory.store("missing"); }, "Missing configuration");
  StoreConfiguration unknown = configuration();
  unknown.driver = "unknown";
  expectError([&unknown]() { StoreFactory::create(unknown); }, "Unknown driver");
  StoreConfiguration custom = configuration({{"ttl", "1000"}});
  custom.driver = "Custom";
  StoreFactory::registerDriver("custom", [](const StoreConfiguration& config) {
    return std::make_shared<MemoryStore>(config);
  });
  std::shared_ptr<Store> customStore = StoreFactory::create(custom);
  anch::ut::assertTrue(customStore->ttl() == 1000ms, "Registered driver with its configuration");
}

void
testFactorySection() {
  anch::conf::Section section;
  section.section("sessions").putValue("driver", "memory").putValue("ttl", "1000");
  section.section("sessions").section("client").putValue("name", "app"); // client.name=app in a file
  section.section("ignored").putValue("ttl", "1000");
  const StoreFactory factory(section);
  const StoreConfiguration& sessions = factory.configuration("sessions");
  anch::ut::assertThat(sessions.driver == "memory", "Unexpected driver {}", sessions.driver);
  anch::ut::assertThat(sessions.parameters.size() == 2, "{} parameters found instead of 2", sessions.parameters.size());
  anch::ut::assertTrue(sessions.parameter("ttl") == "1000", "Unexpected ttl parameter");
  anch::ut::assertTrue(sessions.parameter("client.name") == "app", "Unexpected client.name parameter");
  expectError([&factory]() { factory.configuration("ignored"); }, "Configuration without driver");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH remote cache tests")
    .description("Test AnCH remote caches over the memory store")
    .add("remote-basic", testBasic)
    .add("remote-keys", testKeys)
    .add("remote-ttl", testTtl)
    .add("remote-put-if-absent", testPutIfAbsent)
    .add("remote-invalid-value", testInvalidValue)
    .add("remote-failures", testFailures)
    .add("remote-get-or-load", testGetOrLoad)
    .add("remote-factory", testFactory)
    .add("remote-factory-section", testFactorySection)
    ;
}

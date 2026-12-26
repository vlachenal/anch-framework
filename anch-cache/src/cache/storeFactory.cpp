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
#include "cache/storeFactory.hpp"

#include "cache/cacheException.hpp"
#include "cache/memoryStore.hpp"
#include "conf/configuration.hpp"

#include <algorithm>
#include <cctype>
#include <dlfcn.h>

using anch::cache::CacheException;
using anch::cache::MemoryStore;
using anch::cache::Store;
using anch::cache::StoreConfiguration;
using anch::cache::StoreFactory;

namespace {

  /*! Stores configuration section */
  const std::string CACHE_SECTION("anch::cache");

  /*!
   * Driver name in lower case
   *
   * \param name the driver name
   *
   * \return the name in lower case
   */
  std::string
  lower(std::string_view name) {
    std::string res(name);
    std::transform(res.begin(), res.end(), res.begin(),
		   [](char car) { return static_cast<char>(std::tolower(static_cast<unsigned char>(car))); });
    return res;
  }

  /*!
   * Drivers registry
   */
  struct Drivers {
    /*! Registry mutex */
    std::mutex mutex;
    /*! Drivers by name (lower case) */
    std::map<std::string, anch::cache::Driver, std::less<>> drivers;
    /*! Memory stores by instance name */
    std::map<std::string, std::shared_ptr<MemoryStore>, std::less<>> memory;
    /*! Loaded libraries (never unloaded: stores use their code) */
    std::map<std::string, void*, std::less<>> libraries;

    /*!
     * Registry instance
     *
     * \return the registry
     */
    static Drivers& instance() {
      static Drivers drivers;
      return drivers;
    }

    /*!
     * Find a driver: registered driver, memory stores or library
     *
     * \param name the driver name (lower case)
     *
     * \return the driver
     */
    anch::cache::Driver find(const std::string& name) {
      std::lock_guard<std::mutex> lock(mutex);
      auto iter = drivers.find(name);
      if(iter != drivers.end()) {
	return iter->second;
      }
      if(name == "memory") {
	return [this](const StoreConfiguration& configuration) -> std::shared_ptr<Store> {
	  const std::string instance(configuration.parameter("instance").value_or("default"));
	  std::lock_guard<std::mutex> memoryLock(mutex);
	  auto found = memory.find(instance);
	  if(found == memory.end()) {
	    found = memory.emplace(instance, std::make_shared<MemoryStore>(configuration)).first;
	  }
	  return found->second;
	};
      }
      const std::string library = "libanch-cache-" + name + ".so";
      void* handle = dlopen(library.data(), RTLD_NOW);
      if(handle == NULL) {
	throw CacheException("Unable to load cache driver " + library + ": " + dlerror());
      }
      using Create = Store* (*)(const StoreConfiguration&);
      Create create = reinterpret_cast<Create>(dlsym(handle, "anch_cache_create_store"));
      if(create == NULL) {
	dlclose(handle);
	throw CacheException(library + " is not an AnCH cache driver (anch_cache_create_store not found)");
      }
      libraries.emplace(library, handle);
      anch::cache::Driver driver = [create](const StoreConfiguration& configuration) {
	return std::shared_ptr<Store>(create(configuration));
      };
      drivers.emplace(name, driver);
      return driver;
    }
  };

}

// Constructors +
StoreFactory::StoreFactory(): _configurations(), _stores(), _mutex(std::make_unique<std::mutex>()) {
  // Nothing to do
}

StoreFactory::StoreFactory(const anch::conf::Section& section): StoreFactory() {
  for(const auto& [name, store] : section.getSections()) {
    StoreConfiguration configuration;
    configuration.name = name;
    for(const auto& [key, value] : store.getAllValues()) { // a key which contains '.' is in subsections
      if(key == "driver") {
	configuration.driver = value;
      } else {
	configuration.parameters.emplace(key, value);
      }
    }
    if(!configuration.driver.empty()) {
      add(std::move(configuration));
    }
  }
}
// Constructors -

// Methods +
StoreFactory
StoreFactory::fromConfiguration() {
  const anch::conf::Section* section = anch::conf::Configuration::inst().section(CACHE_SECTION);
  if(section == NULL) {
    return StoreFactory();
  }
  return StoreFactory(*section);
}

void
StoreFactory::add(StoreConfiguration configuration) {
  std::lock_guard<std::mutex> lock(*_mutex);
  std::string name = configuration.name;
  _stores.erase(name);
  _configurations.insert_or_assign(std::move(name), std::move(configuration));
}

const StoreConfiguration&
StoreFactory::configuration(std::string_view name) const {
  auto iter = _configurations.find(name);
  if(iter == _configurations.end()) {
    throw CacheException("Cache configuration " + std::string(name) + " does not exist");
  }
  return iter->second;
}

std::shared_ptr<Store>
StoreFactory::store(std::string_view name) {
  std::lock_guard<std::mutex> lock(*_mutex);
  auto iter = _stores.find(name);
  if(iter != _stores.end()) {
    return iter->second;
  }
  std::shared_ptr<Store> res = create(configuration(name));
  _stores.emplace(std::string(name), res);
  return res;
}

std::shared_ptr<Store>
StoreFactory::create(const StoreConfiguration& configuration) {
  if(configuration.driver.empty()) {
    throw CacheException("Cache configuration " + configuration.name + " has no driver");
  }
  anch::cache::Driver driver = Drivers::instance().find(lower(configuration.driver));
  std::shared_ptr<Store> store = driver(configuration);
  if(!store) {
    throw CacheException("Driver " + configuration.driver + " did not create a store for " + configuration.name);
  }
  return store;
}

void
StoreFactory::registerDriver(std::string_view name, anch::cache::Driver driver) {
  Drivers& drivers = Drivers::instance();
  std::lock_guard<std::mutex> lock(drivers.mutex);
  drivers.drivers.insert_or_assign(lower(name), std::move(driver));
}
// Methods -

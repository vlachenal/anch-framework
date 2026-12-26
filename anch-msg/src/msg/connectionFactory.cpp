/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2026 Vincent Lachenal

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
#include "msg/connectionFactory.hpp"

#include "msg/memoryBroker.hpp"
#include "msg/msgException.hpp"
#include "conf/configuration.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <mutex>
#include <dlfcn.h>

using anch::msg::ConnectionFactory;
using anch::msg::ConnectionConfiguration;
using anch::msg::Connection;
using anch::msg::MsgException;


namespace {

  /*! Drivers configuration section */
  const std::string MSG_SECTION("anch::msg");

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
    std::map<std::string, anch::msg::Driver, std::less<>> drivers;
    /*! Memory brokers by name */
    std::map<std::string, std::unique_ptr<anch::msg::MemoryBroker>, std::less<>> brokers;
    /*! Loaded libraries (never unloaded: connections use their code) */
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
     * Find a driver: registered driver, memory brokers or library
     *
     * \param name the driver name (lower case)
     *
     * \return the driver
     */
    anch::msg::Driver find(const std::string& name) {
      std::lock_guard<std::mutex> lock(mutex);
      auto iter = drivers.find(name);
      if(iter != drivers.end()) {
	return iter->second;
      }
      if(name == "memory") {
	return [this](const ConnectionConfiguration& configuration) {
	  const std::string broker(configuration.parameter("broker").value_or("default"));
	  std::lock_guard<std::mutex> brokersLock(mutex);
	  auto found = brokers.find(broker);
	  if(found == brokers.end()) {
	    found = brokers.emplace(broker, std::make_unique<anch::msg::MemoryBroker>()).first;
	  }
	  return found->second->connect();
	};
      }
      const std::string library = "libanch-msg-" + name + ".so";
      void* handle = dlopen(library.data(), RTLD_NOW);
      if(handle == NULL) {
	throw MsgException("Unable to load messaging driver " + library + ": " + dlerror());
      }
      using Create = Connection* (*)(const ConnectionConfiguration&);
      Create create = reinterpret_cast<Create>(dlsym(handle, "anch_msg_create_connection"));
      if(create == NULL) {
	dlclose(handle);
	throw MsgException(library + " is not an AnCH messaging driver (anch_msg_create_connection not found)");
      }
      libraries.emplace(library, handle);
      anch::msg::Driver driver = [create](const ConnectionConfiguration& configuration) {
	return std::shared_ptr<Connection>(create(configuration));
      };
      drivers.emplace(name, driver);
      return driver;
    }
  };

}


// ConnectionConfiguration +
std::optional<std::string_view>
ConnectionConfiguration::parameter(std::string_view key) const {
  auto iter = parameters.find(key);
  if(iter == parameters.end()) {
    return std::nullopt;
  }
  return std::string_view(iter->second);
}
int64_t
ConnectionConfiguration::integer(std::string_view key, int64_t defaultValue, int64_t min, int64_t max) const {
  std::optional<std::string_view> value = parameter(key);
  if(!value) {
    return defaultValue;
  }
  int64_t res = 0;
  const auto [ptr, error] = std::from_chars(value->data(), value->data() + value->size(), res);
  if(error != std::errc() || ptr != value->data() + value->size() || res < min || res > max) {
    throw MsgException("Messaging configuration " + name + ": invalid " + std::string(key) + " '" + std::string(*value) + "'");
  }
  return res;
}

bool
ConnectionConfiguration::boolean(std::string_view key, bool defaultValue) const {
  std::optional<std::string_view> value = parameter(key);
  if(!value) {
    return defaultValue;
  }
  if(*value != "true" && *value != "false") {
    throw MsgException("Messaging configuration " + name + ": invalid " + std::string(key) + " '" + std::string(*value) + "'");
  }
  return *value == "true";
}
// ConnectionConfiguration -

// Constructors +
ConnectionFactory::ConnectionFactory(): _configurations() {
  // Nothing to do
}

ConnectionFactory::ConnectionFactory(const anch::conf::Section& section): _configurations() {
  for(const auto& [name, connection] : section.getSections()) {
    ConnectionConfiguration configuration;
    configuration.name = name;
    for(const auto& [key, value] : connection.getAllValues()) { // kafka.linger.ms is in subsections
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
ConnectionFactory
ConnectionFactory::fromConfiguration() {
  const anch::conf::Section* section = anch::conf::Configuration::inst().section(MSG_SECTION);
  if(section == NULL) {
    return ConnectionFactory();
  }
  return ConnectionFactory(*section);
}

void
ConnectionFactory::add(ConnectionConfiguration configuration) {
  std::string name = configuration.name;
  _configurations.insert_or_assign(std::move(name), std::move(configuration));
}

const ConnectionConfiguration&
ConnectionFactory::configuration(std::string_view name) const {
  auto iter = _configurations.find(name);
  if(iter == _configurations.end()) {
    throw MsgException("Messaging configuration " + std::string(name) + " does not exist");
  }
  return iter->second;
}

std::shared_ptr<Connection>
ConnectionFactory::connect(std::string_view name) const {
  return connect(configuration(name));
}

std::shared_ptr<Connection>
ConnectionFactory::connect(const ConnectionConfiguration& configuration) {
  if(configuration.driver.empty()) {
    throw MsgException("Messaging configuration " + configuration.name + " has no driver");
  }
  anch::msg::Driver driver = Drivers::instance().find(lower(configuration.driver));
  std::shared_ptr<Connection> connection = driver(configuration);
  if(!connection) {
    throw MsgException("Driver " + configuration.driver + " did not create a connection for "
		       + configuration.name, true);
  }
  return connection;
}

void
ConnectionFactory::registerDriver(std::string_view name, anch::msg::Driver driver) {
  Drivers& drivers = Drivers::instance();
  std::lock_guard<std::mutex> lock(drivers.mutex);
  drivers.drivers.insert_or_assign(lower(name), std::move(driver));
}
// Methods -

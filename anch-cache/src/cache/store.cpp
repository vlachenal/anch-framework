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
#include "cache/store.hpp"

#include "log/loggerFactory.hpp"

#include <charconv>

using anch::cache::CacheException;
using anch::cache::Failures;
using anch::cache::MemoryStore;
using anch::cache::Store;
using anch::cache::StoreConfiguration;

namespace {

  /*!
   * Library logger
   *
   * \return the logger
   */
  const anch::log::Logger&
  logger() {
    return anch::log::LoggerFactory::getLogger("anch::cache");
  }

  /*!
   * Error of a store parameter
   *
   * \param configuration the store configuration
   * \param key the parameter key
   * \param value the parameter value
   * \param expected what is expected
   *
   * \return the exception
   */
  CacheException
  invalid(const StoreConfiguration& configuration, std::string_view key, std::string_view value,
	  std::string_view expected) {
    return CacheException("Cache configuration " + configuration.name + ": invalid " + std::string(key) + " '"
			  + std::string(value) + "' (" + std::string(expected) + ')');
  }

  /*!
   * Expiration time of a value
   *
   * \param ttl the time to live
   *
   * \return the expiration time
   */
  std::chrono::steady_clock::time_point
  expiration(std::chrono::milliseconds ttl) {
    return (ttl.count() <= 0) ? std::chrono::steady_clock::time_point::max() : std::chrono::steady_clock::now() + ttl;
  }

}

// CacheException +
CacheException::CacheException(const std::string& msg): std::runtime_error(msg) {
  // Nothing to do
}

CacheException::~CacheException() noexcept {
  // Nothing to do
}
// CacheException -

// StoreConfiguration +
std::optional<std::string_view>
StoreConfiguration::parameter(std::string_view key) const {
  auto iter = parameters.find(key);
  if(iter == parameters.end()) {
    return std::nullopt;
  }
  return std::string_view(iter->second);
}
int64_t
StoreConfiguration::integer(std::string_view key, int64_t defaultValue, int64_t min, int64_t max) const {
  std::optional<std::string_view> value = parameter(key);
  if(!value) {
    return defaultValue;
  }
  int64_t res = 0;
  const auto [ptr, error] = std::from_chars(value->data(), value->data() + value->size(), res);
  if(error != std::errc() || ptr != value->data() + value->size() || res < min || res > max) {
    throw CacheException("Cache configuration " + name + ": invalid " + std::string(key) + " '" + std::string(*value) + "'");
  }
  return res;
}

bool
StoreConfiguration::boolean(std::string_view key, bool defaultValue) const {
  std::optional<std::string_view> value = parameter(key);
  if(!value) {
    return defaultValue;
  }
  if(*value != "true" && *value != "false") {
    throw CacheException("Cache configuration " + name + ": invalid " + std::string(key) + " '" + std::string(*value) + "'");
  }
  return *value == "true";
}
// StoreConfiguration -

// Store +
Store::Store(const StoreConfiguration& configuration, Failures failures):
  _name(configuration.name), _ttl(0), _failures(failures) {
  if(std::optional<std::string_view> ttl = configuration.parameter("ttl")) {
    int64_t value = 0;
    auto [end, error] = std::from_chars(ttl->data(), ttl->data() + ttl->size(), value);
    if(error != std::errc() || end != ttl->data() + ttl->size() || value < 0) {
      throw invalid(configuration, "ttl", *ttl, "milliseconds");
    }
    _ttl = std::chrono::milliseconds(value);
  }
  if(std::optional<std::string_view> policy = configuration.parameter("failures")) {
    if(*policy == "miss") {
      _failures = Failures::MISS;
    } else if(*policy == "throw") {
      _failures = Failures::THROW;
    } else {
      throw invalid(configuration, "failures", *policy, "miss or throw");
    }
  }
}

Store::~Store() {
  // Nothing to do
}

std::vector<std::optional<std::string>>
Store::getAll(std::span<const std::string> keys) {
  std::vector<std::optional<std::string>> values;
  values.reserve(keys.size());
  for(const std::string& key : keys) {
    values.push_back(get(key));
  }
  return values;
}

const std::string&
Store::name() const {
  return _name;
}

std::chrono::milliseconds
Store::ttl() const {
  return _ttl;
}

Failures
Store::failures() const {
  return _failures;
}
// Store -

// MemoryStore +
MemoryStore::MemoryStore(const StoreConfiguration& configuration):
  Store(configuration, Failures::THROW), _values(), _mutex() {
  // Nothing to do
}

MemoryStore::~MemoryStore() {
  // Nothing to do
}

std::optional<std::string>
MemoryStore::get(std::string_view key) {
  std::lock_guard<std::mutex> lock(_mutex);
  auto iter = _values.find(key);
  if(iter == _values.end()) {
    return std::nullopt;
  }
  if(iter->second.expires <= std::chrono::steady_clock::now()) {
    _values.erase(iter);
    return std::nullopt;
  }
  return iter->second.bytes;
}

void
MemoryStore::set(std::string_view key, std::string_view value, std::chrono::milliseconds ttl) {
  std::lock_guard<std::mutex> lock(_mutex);
  _values.insert_or_assign(std::string(key), Value{std::string(value), expiration(ttl)});
}

bool
MemoryStore::add(std::string_view key, std::string_view value, std::chrono::milliseconds ttl) {
  std::lock_guard<std::mutex> lock(_mutex);
  auto iter = _values.find(key);
  if(iter != _values.end() && iter->second.expires > std::chrono::steady_clock::now()) {
    return false;
  }
  _values.insert_or_assign(std::string(key), Value{std::string(value), expiration(ttl)});
  return true;
}

void
MemoryStore::remove(std::string_view key) {
  std::lock_guard<std::mutex> lock(_mutex);
  auto iter = _values.find(key);
  if(iter != _values.end()) {
    _values.erase(iter);
  }
}
// MemoryStore -

// Remote caches +
void
anch::cache::detail::failure(std::string_view cache, std::string_view operation, const std::exception& error) {
  logger().warn("Cache ", cache, ": ", operation, " failed, ignored: ", error.what());
}

void
anch::cache::detail::invalidValue(std::string_view cache, std::string_view key, const std::exception& error) {
  logger().warn("Cache ", cache, ": value of ", key, " can not be read, removed: ", error.what());
}
// Remote caches -

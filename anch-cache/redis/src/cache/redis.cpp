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
#include "cache/redis.hpp"

#include "cache/cacheException.hpp"
#include "cache/storeFactory.hpp"

#include "log/loggerFactory.hpp"
#include "redis/client.hpp"
#include "resourcePool.hpp"

#include <charconv>

using anch::cache::CacheException;
using anch::cache::Failures;
using anch::cache::Store;
using anch::cache::StoreConfiguration;
using anch::redis::Command;
using anch::redis::Link;
using anch::redis::Reply;

namespace {

  /*!
   * Driver logger
   *
   * \return the logger
   */
  const anch::log::Logger&
  logger() {
    return anch::log::LoggerFactory::getLogger("anch::cache::redis");
  }

  /*!
   * Raise a cache exception (Redis client errors)
   *
   * \param message the error message
   */
  [[noreturn]] void
  raise(const std::string& message, bool) {
    throw CacheException(message);
  }

  /*!
   * Server of the connections pool
   */
  struct Target {
    /*! Server */
    std::shared_ptr<const anch::redis::Endpoint> endpoint;
    /*! Replies waiting time */
    std::chrono::milliseconds timeout;
  };

  /*!
   * Create a connection (resource pool)
   *
   * \param target the server
   *
   * \return the connection
   */
  std::shared_ptr<Link>
  open(const Target& target) {
    return std::make_shared<Link>(target.endpoint, target.timeout, raise);
  }

  /*! Connections pool */
  using Pool = anch::ResourcePool<Link, Target, open>;

  /*!
   * Integer parameter
   *
   * \param configuration the store configuration
   * \param key the parameter key
   * \param defaultValue the default value
   * \param min the minimum value
   *
   * \return the value
   */
  int64_t
  integer(const StoreConfiguration& configuration, std::string_view key, int64_t defaultValue, int64_t min) {
    std::optional<std::string_view> text = configuration.parameter(key);
    if(!text) {
      return defaultValue;
    }
    int64_t value = 0;
    auto [end, status] = std::from_chars(text->data(), text->data() + text->size(), value);
    if(status != std::errc() || end != text->data() + text->size() || value < min) {
      throw CacheException("Cache configuration " + configuration.name + ": invalid " + std::string(key) + " '"
			   + std::string(*text) + "'");
    }
    return value;
  }

  /*!
   * Redis store
   */
  class RedisStore: public Store {
  private:
    /*! Keys prefix */
    std::string _prefix;
    /*! Replies and free connections waiting time */
    std::chrono::milliseconds _timeout;
    /*! Server */
    std::shared_ptr<const anch::redis::Endpoint> _endpoint;
    /*! Connections */
    std::unique_ptr<Pool> _pool;

  public:
    /*!
     * \ref RedisStore constructor
     *
     * \param configuration the store configuration
     */
    explicit RedisStore(const StoreConfiguration& configuration):
      Store(configuration, Failures::THROW), _prefix(configuration.parameter("key-prefix").value_or("")),
      _timeout(integer(configuration, "timeout", 1000, 1)),
      _endpoint(std::make_shared<const anch::redis::Endpoint>(
	anch::redis::endpointOf("Cache configuration " + configuration.name, configuration.parameters, logger(), raise))),
      _pool() {
      const std::size_t size = static_cast<std::size_t>(integer(configuration, "pool", 8, 1));
      _pool = std::make_unique<Pool>(Target{_endpoint, _timeout}, size, 0, _timeout);
    }

    std::optional<std::string> get(std::string_view key) override {
      Reply reply = call({"GET", _prefix + std::string(key)});
      return value(reply.get());
    }

    std::vector<std::optional<std::string>> getAll(std::span<const std::string> keys) override {
      if(keys.empty()) {
	return {};
      }
      Command command{"MGET"};
      for(const std::string& key : keys) {
	command.push_back(_prefix + key);
      }
      Reply reply = call(command);
      if(reply->type != REDIS_REPLY_ARRAY || reply->elements != keys.size()) {
	throw CacheException("Redis MGET: unexpected reply");
      }
      std::vector<std::optional<std::string>> values;
      values.reserve(keys.size());
      for(std::size_t i = 0 ; i < reply->elements ; ++i) {
	values.push_back(value(reply->element[i]));
      }
      return values;
    }

    void set(std::string_view key, std::string_view value, std::chrono::milliseconds ttl) override {
      Command command{"SET", _prefix + std::string(key), std::string(value)};
      if(ttl.count() > 0) {
	command.insert(command.end(), {"PX", std::to_string(ttl.count())});
      }
      call(command);
    }

    bool add(std::string_view key, std::string_view value, std::chrono::milliseconds ttl) override {
      Command command{"SET", _prefix + std::string(key), std::string(value), "NX"};
      if(ttl.count() > 0) {
	command.insert(command.end(), {"PX", std::to_string(ttl.count())});
      }
      Reply reply = call(command);
      return reply->type != REDIS_REPLY_NIL;
    }

    void remove(std::string_view key) override {
      call({"UNLINK", _prefix + std::string(key)});
    }

  private:
    /*!
     * Send a command with a connection of the pool
     *
     * \param command the command
     *
     * \return the reply
     */
    Reply call(const Command& command) {
      try {
	auto link = _pool->borrowResource();
	return link.get().call(command);
      } catch(const anch::TimeoutException&) {
	throw CacheException("Redis server " + _endpoint->name() + ": no free connection after "
			     + std::to_string(_timeout.count()) + " ms");
      }
    }

    /*!
     * Value of a reply
     *
     * \param reply the reply
     *
     * \return the value, \c std::nullopt for \c nil
     */
    static std::optional<std::string> value(const redisReply* reply) {
      if(reply->type == REDIS_REPLY_NIL) {
	return std::nullopt;
      }
      if(reply->type != REDIS_REPLY_STRING) {
	throw CacheException("Redis: unexpected reply type " + std::to_string(reply->type));
      }
      return std::string(anch::redis::text(reply));
    }
  };

}

std::shared_ptr<Store>
anch::cache::redis::connect(const StoreConfiguration& configuration) {
  return std::make_shared<RedisStore>(configuration);
}

extern "C" Store*
anch_cache_create_store(const StoreConfiguration& configuration) {
  return new RedisStore(configuration);
}

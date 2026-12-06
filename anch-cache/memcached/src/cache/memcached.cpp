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
#include "cache/memcached.hpp"

#include "cache/cacheException.hpp"
#include "cache/memcachedProtocol.hpp"
#include "cache/storeFactory.hpp"

#include "crypto/tls.hpp"
#include "log/loggerFactory.hpp"
#include "network/ioException.hpp"
#include "network/socket.hpp"
#include "network/tlsSocket.hpp"
#include "resourcePool.hpp"

#include <atomic>
#include <charconv>
#include <map>

using anch::cache::CacheException;
using anch::cache::Failures;
using anch::cache::Store;
using anch::cache::StoreConfiguration;
using anch::cache::memcached::Response;
using anch::cache::memcached::ResponseParser;
using anch::cache::memcached::Ring;

namespace {

  /*!
   * Driver logger
   *
   * \return the logger
   */
  const anch::log::Logger&
  logger() {
    return anch::log::LoggerFactory::getLogger("anch::cache::memcached");
  }

  /*!
   * Server failure (connection or I/O error): the server is not used during the retry delay
   */
  class ServerFailure: public CacheException {
  public:
    using CacheException::CacheException;
  };

  /*!
   * Driver settings
   */
  struct Settings {
    /*! Store name */
    std::string name;
    /*! Servers: host and port */
    std::vector<std::pair<std::string, uint16_t>> servers;
    /*! TLS context, \c nullptr without TLS */
    std::shared_ptr<const anch::crypto::TlsContext> tls;
    /*! User (authentication) */
    std::optional<std::string> user;
    /*! Password (authentication) */
    std::string password;
    /*! Connections by server */
    std::size_t pool = 8;
    /*! Replies and free connections waiting time */
    std::chrono::milliseconds timeout{1000};
    /*! Delay during which a failed server is not used */
    std::chrono::milliseconds retryDelay{5000};

    /*!
     * Read the settings of a configuration
     *
     * \param configuration the store configuration
     *
     * \return the settings
     */
    static Settings of(const StoreConfiguration& configuration) {
      const auto error = [&configuration](const std::string& message) {
	return CacheException("Cache configuration " + configuration.name + ": " + message);
      };
      const auto number = [&configuration, &error](std::string_view key, int64_t defaultValue, int64_t min) {
	std::optional<std::string_view> text = configuration.parameter(key);
	if(!text) {
	  return defaultValue;
	}
	int64_t value = 0;
	auto [end, status] = std::from_chars(text->data(), text->data() + text->size(), value);
	if(status != std::errc() || end != text->data() + text->size() || value < min) {
	  throw error("invalid " + std::string(key) + " '" + std::string(*text) + "'");
	}
	return value;
      };
      Settings settings;
      settings.name = configuration.name;
      std::string_view servers = configuration.parameter("servers").value_or("localhost:11211");
      while(!servers.empty()) {
	const std::size_t comma = servers.find(',');
	std::string_view server = servers.substr(0, comma);
	servers = (comma == std::string_view::npos) ? std::string_view() : servers.substr(comma + 1);
	while(!server.empty() && server.front() == ' ') {
	  server.remove_prefix(1);
	}
	while(!server.empty() && server.back() == ' ') {
	  server.remove_suffix(1);
	}
	std::string host;
	std::string_view port = "11211";
	if(server.starts_with('[')) {
	  const std::size_t close = server.find(']');
	  if(close == std::string_view::npos) {
	    throw error("invalid server '" + std::string(server) + "'");
	  }
	  host = std::string(server.substr(1, close - 1));
	  if(close + 1 < server.size()) {
	    if(server[close + 1] != ':') {
	      throw error("invalid server '" + std::string(server) + "'");
	    }
	    port = server.substr(close + 2);
	  }
	} else {
	  const std::size_t colon = server.rfind(':');
	  host = std::string(server.substr(0, colon));
	  if(colon != std::string_view::npos) {
	    port = server.substr(colon + 1);
	  }
	}
	uint16_t value = 0;
	auto [end, status] = std::from_chars(port.data(), port.data() + port.size(), value);
	if(host.empty() || status != std::errc() || end != port.data() + port.size() || value == 0) {
	  throw error("invalid server '" + std::string(server) + "'");
	}
	settings.servers.emplace_back(std::move(host), value);
      }
      if(settings.servers.empty()) {
	throw error("no server");
      }
      std::string_view tls = configuration.parameter("tls").value_or("false");
      if(tls != "true" && tls != "false") {
	throw error("invalid tls '" + std::string(tls) + "'");
      }
      settings.tls = tlsContext(configuration, tls == "true");
      std::optional<std::string_view> user = configuration.parameter("user");
      std::optional<std::string_view> password = configuration.parameter("password");
      if(user.has_value() != password.has_value()) {
	throw error("user and password go together");
      }
      if(user) {
	settings.user = std::string(*user);
	settings.password = std::string(*password);
      }
      settings.pool = static_cast<std::size_t>(number("pool", 8, 1));
      settings.timeout = std::chrono::milliseconds(number("timeout", 1000, 1));
      settings.retryDelay = std::chrono::milliseconds(number("retry-delay", 5000, 0));
      return settings;
    }

    /*!
     * TLS context (parameters tls-ca, tls-cert, tls-key, tls-key-password, tls-verify)
     *
     * \param configuration the store configuration
     * \param secure \c true with TLS
     *
     * \return the context, \c nullptr without TLS
     */
    static std::shared_ptr<const anch::crypto::TlsContext> tlsContext(const StoreConfiguration& configuration,
								       bool secure) {
      const auto error = [&configuration](const std::string& message) {
	return CacheException("Cache configuration " + configuration.name + ": " + message);
      };
      if(!secure) {
	for(const auto& [key, value] : configuration.parameters) {
	  if(key.starts_with("tls-")) {
	    throw error(key + " needs tls=true");
	  }
	}
	return nullptr;
      }
      anch::crypto::TlsOptions options;
      options.ca = configuration.parameter("tls-ca").value_or("");
      options.certificate = configuration.parameter("tls-cert").value_or("");
      options.key = configuration.parameter("tls-key").value_or("");
      if(std::optional<std::string_view> password = configuration.parameter("tls-key-password")) {
	options.keyPassword = std::string(*password);
      }
      std::string_view verify = configuration.parameter("tls-verify").value_or("true");
      if(verify != "true" && verify != "false") {
	throw error("invalid tls-verify '" + std::string(verify) + "'");
      }
      options.verify = (verify == "true");
      if(options.certificate.empty() != options.key.empty()) {
	throw error("tls-cert and tls-key go together");
      }
      if(options.keyPassword && options.key.empty()) {
	throw error("tls-key-password needs tls-key");
      }
      if(!options.verify) {
	logger().warn("Cache configuration ", configuration.name,
		      ": server certificate is not checked (tls-verify=false)");
      }
      try {
	return anch::crypto::TlsContext::client(options);
      } catch(const anch::crypto::TlsException& tlsError) {
	throw error(std::string("invalid TLS configuration: ") + tlsError.what());
      }
    }
  };

  /*!
   * Server of a connection
   */
  struct Endpoint {
    /*! Settings */
    std::shared_ptr<const Settings> settings;
    /*! Server index */
    std::size_t index;

    /*!
     * Server name
     *
     * \return \c host:port
     */
    std::string name() const {
      const auto& [host, port] = settings->servers[index];
      return host + ':' + std::to_string(port);
    }
  };

  /*!
   * One memcached connection
   */
  class Connection {
  private:
    /*! Server */
    Endpoint _endpoint;
    /*! Socket (without TLS) */
    anch::network::Socket _socket;
    /*! TLS connection */
    anch::network::TlsSocket _tls;
    /*! Replies parser */
    ResponseParser _parser;
    /*! \c false after an error: the connection is not given back to its pool */
    bool _valid;

  public:
    /*!
     * \ref Connection constructor: connects and authenticates
     *
     * \param endpoint the server
     *
     * \throw ServerFailure when the server can not be reached
     * \throw anch::cache::CacheException when authentication fails
     */
    explicit Connection(const Endpoint& endpoint):
      _endpoint(endpoint), _socket(), _tls(), _parser(), _valid(true) {
      const Settings& settings = *_endpoint.settings;
      const auto& [host, port] = settings.servers[_endpoint.index];
      try {
	anch::network::Socket socket = anch::network::Socket::connect(host, port, anch::network::SocketType::TCP);
	socket.setReceiveTimeout(settings.timeout);
	socket.setSendTimeout(settings.timeout);
	if(settings.tls) {
	  _tls = anch::network::TlsSocket(settings.tls, std::move(socket), host);
	} else {
	  _socket = std::move(socket);
	}
      } catch(const std::exception& error) {
	throw ServerFailure("Unable to connect to memcached server " + _endpoint.name() + ": " + error.what());
      }
      if(settings.user) {
	std::vector<Response> replies = exchange(anch::cache::memcached::authCommand(*settings.user, settings.password),
						 1);
	if(replies.front().type != Response::Type::STORED) {
	  throw CacheException("memcached server " + _endpoint.name() + ": authentication failed ("
			       + replies.front().data + ')');
	}
      }
    }

    Connection(const Connection&) = delete;

    /*!
     * Check the connection (resource pool)
     *
     * \return \c true when it can be used again
     */
    bool isValid() const {
      return _valid;
    }

    /*!
     * Send commands and read their replies
     *
     * \param commands the commands
     * \param count the number of replies
     *
     * \return the replies
     *
     * \throw ServerFailure on I/O errors and invalid replies
     */
    std::vector<Response> exchange(const std::string& commands, std::size_t count) {
      std::vector<Response> replies;
      replies.reserve(count);
      try {
	if(_endpoint.settings->tls) {
	  _tls.sendAll(commands.data(), commands.size());
	} else {
	  _socket.sendAll(commands.data(), commands.size());
	}
	char buffer[16384];
	while(replies.size() < count) {
	  std::optional<Response> reply = _parser.next();
	  if(reply) {
	    replies.push_back(std::move(*reply));
	    continue;
	  }
	  const std::size_t size = _endpoint.settings->tls ? _tls.receive(buffer, sizeof(buffer))
	    : _socket.receive(buffer, sizeof(buffer));
	  if(size == 0) {
	    throw CacheException("connection closed by server");
	  }
	  _parser.feed(std::string_view(buffer, size));
	}
      } catch(const anch::network::IOException& error) {
	_valid = false;
	throw ServerFailure("memcached server " + _endpoint.name() + ": "
			    + (error.code() == std::errc::resource_unavailable_try_again ? std::string("no reply")
			       : std::string(error.what())));
      } catch(const CacheException& error) {
	_valid = false;
	throw ServerFailure("memcached server " + _endpoint.name() + ": " + error.what());
      }
      return replies;
    }
  };

  /*!
   * Create a connection (resource pool)
   *
   * \param endpoint the server
   *
   * \return the connection
   */
  std::shared_ptr<Connection>
  open(const Endpoint& endpoint) {
    return std::make_shared<Connection>(endpoint);
  }

  /*! Connections pool */
  using Pool = anch::ResourcePool<Connection, Endpoint, open>;

  /*!
   * Server: connections pool and availability
   */
  struct Server {
    /*! Server */
    Endpoint endpoint;
    /*! Connections */
    std::unique_ptr<Pool> pool;
    /*! Time until which the server is not used (steady clock, milliseconds) */
    std::atomic<int64_t> downUntil{0};
  };

  /*!
   * Current time in milliseconds (steady clock)
   *
   * \return the time
   */
  int64_t
  nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()
								  .time_since_epoch()).count();
  }

  /*!
   * memcached store
   */
  class MemcachedStore: public Store {
  private:
    /*! Settings */
    std::shared_ptr<const Settings> _settings;
    /*! Keys distribution */
    Ring _ring;
    /*! Servers */
    std::vector<std::unique_ptr<Server>> _servers;

  public:
    /*!
     * \ref MemcachedStore constructor
     *
     * \param configuration the store configuration
     */
    explicit MemcachedStore(const StoreConfiguration& configuration):
      Store(configuration, Failures::MISS), _settings(std::make_shared<const Settings>(Settings::of(configuration))),
      _ring(_settings->servers), _servers() {
      for(std::size_t i = 0 ; i < _settings->servers.size() ; ++i) {
	auto server = std::make_unique<Server>();
	server->endpoint = Endpoint{_settings, i};
	server->pool = std::make_unique<Pool>(server->endpoint, _settings->pool, 0, _settings->timeout);
	_servers.push_back(std::move(server));
      }
    }

    std::optional<std::string> get(std::string_view key) override {
      const std::string memcachedKey = anch::cache::memcached::keyOf(key);
      Response reply = single(memcachedKey, anch::cache::memcached::getCommand(memcachedKey));
      if(reply.type == Response::Type::VALUE) {
	return std::move(reply.data);
      }
      if(reply.type == Response::Type::MISS) {
	return std::nullopt;
      }
      throw unexpected("get", reply);
    }

    std::vector<std::optional<std::string>> getAll(std::span<const std::string> keys) override {
      std::vector<std::optional<std::string>> values(keys.size());
      // Keys of each server, sent at once
      std::map<std::size_t, std::vector<std::size_t>> byServer;
      std::vector<std::string> memcachedKeys;
      memcachedKeys.reserve(keys.size());
      for(std::size_t i = 0 ; i < keys.size() ; ++i) {
	memcachedKeys.push_back(anch::cache::memcached::keyOf(keys[i]));
	byServer[_ring.server(memcachedKeys.back())].push_back(i);
      }
      for(const auto& [server, indexes] : byServer) {
	std::string commands;
	for(std::size_t index : indexes) {
	  commands += anch::cache::memcached::getCommand(memcachedKeys[index]);
	}
	try {
	  std::vector<Response> replies = exchange(server, commands, indexes.size());
	  for(std::size_t i = 0 ; i < indexes.size() ; ++i) {
	    if(replies[i].type == Response::Type::VALUE) {
	      values[indexes[i]] = std::move(replies[i].data);
	    } else if(replies[i].type != Response::Type::MISS) {
	      throw unexpected("getAll", replies[i]);
	    }
	  }
	} catch(const CacheException& error) {
	  if(failures() == Failures::THROW) {
	    throw;
	  }
	  // Values of the other servers are kept
	  logger().warn("Cache ", name(), ": getAll failed on ", _servers[server]->endpoint.name(), ", ignored: ",
			error.what());
	}
      }
      return values;
    }

    void set(std::string_view key, std::string_view value, std::chrono::milliseconds ttl) override {
      const std::string memcachedKey = anch::cache::memcached::keyOf(key);
      const int64_t expiration = anch::cache::memcached::expirationOf(ttl, std::chrono::system_clock::now());
      Response reply = single(memcachedKey, anch::cache::memcached::setCommand(memcachedKey, value, expiration, false));
      if(reply.type != Response::Type::HEAD) {
	throw unexpected("set", reply);
      }
    }

    bool add(std::string_view key, std::string_view value, std::chrono::milliseconds ttl) override {
      const std::string memcachedKey = anch::cache::memcached::keyOf(key);
      const int64_t expiration = anch::cache::memcached::expirationOf(ttl, std::chrono::system_clock::now());
      Response reply = single(memcachedKey, anch::cache::memcached::setCommand(memcachedKey, value, expiration, true));
      if(reply.type == Response::Type::HEAD) {
	return true;
      }
      if(reply.type == Response::Type::NOT_STORED) {
	return false;
      }
      throw unexpected("add", reply);
    }

    void remove(std::string_view key) override {
      const std::string memcachedKey = anch::cache::memcached::keyOf(key);
      Response reply = single(memcachedKey, anch::cache::memcached::deleteCommand(memcachedKey));
      if(reply.type != Response::Type::HEAD && reply.type != Response::Type::NOT_FOUND) {
	throw unexpected("remove", reply);
      }
    }

  private:
    /*!
     * Send a command to the server of a key
     *
     * \param key the memcached key
     * \param command the command
     *
     * \return the reply
     */
    Response single(const std::string& key, const std::string& command) {
      std::vector<Response> replies = exchange(_ring.server(key), command, 1);
      return std::move(replies.front());
    }

    /*!
     * Send commands to a server
     *
     * \param index the server index
     * \param commands the commands
     * \param count the number of replies
     *
     * \return the replies
     */
    std::vector<Response> exchange(std::size_t index, const std::string& commands, std::size_t count) {
      Server& server = *_servers[index];
      const int64_t downUntil = server.downUntil.load(std::memory_order_relaxed);
      if(downUntil > nowMs()) {
	throw CacheException("memcached server " + server.endpoint.name() + " is unavailable (failed less than "
			     + std::to_string(_settings->retryDelay.count()) + " ms ago)");
      }
      try {
	auto connection = server.pool->borrowResource();
	return connection.get().exchange(commands, count);
      } catch(const anch::TimeoutException&) {
	throw CacheException("memcached server " + server.endpoint.name() + ": no free connection after "
			     + std::to_string(_settings->timeout.count()) + " ms");
      } catch(const ServerFailure& error) {
	server.downUntil.store(nowMs() + _settings->retryDelay.count(), std::memory_order_relaxed);
	logger().warn("Cache ", name(), ": ", error.what(), " ; server not used during ", _settings->retryDelay.count(),
		      " ms");
	throw CacheException(error.what());
      }
    }

    /*!
     * Error of an unexpected reply
     *
     * \param operation the operation
     * \param reply the reply
     *
     * \return the exception
     */
    CacheException unexpected(std::string_view operation, const Response& reply) const {
      return CacheException("memcached " + std::string(operation) + ": unexpected reply"
			    + (reply.data.empty() ? std::string() : " (" + reply.data + ')'));
    }
  };

}

std::shared_ptr<Store>
anch::cache::memcached::connect(const StoreConfiguration& configuration) {
  return std::make_shared<MemcachedStore>(configuration);
}

extern "C" Store*
anch_cache_create_store(const StoreConfiguration& configuration) {
  return new MemcachedStore(configuration);
}

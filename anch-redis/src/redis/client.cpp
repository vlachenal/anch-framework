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
#include "redis/client.hpp"

#include "network/ioException.hpp"

#include <charconv>
#include <exception>
#include <stdexcept>

using anch::redis::Endpoint;
using anch::redis::Link;
using anch::redis::Reply;

namespace {

  /*!
   * Decode a percent-encoded URL part
   *
   * \param value the encoded value
   *
   * \return the value
   *
   * \throw std::invalid_argument on invalid encoding
   */
  std::string
  percentDecode(std::string_view value) {
    std::string res;
    for(std::size_t i = 0 ; i < value.size() ; ++i) {
      if(value[i] != '%') {
	res += value[i];
	continue;
      }
      unsigned int code = 0;
      if(i + 2 >= value.size()
	 || std::from_chars(value.data() + i + 1, value.data() + i + 3, code, 16).ptr != value.data() + i + 3) {
	throw std::invalid_argument("invalid percent encoding");
      }
      res += static_cast<char>(code);
      i += 2;
    }
    return res;
  }

  /*!
   * Integer value
   *
   * \param value the text
   *
   * \return the value, if it is an integer
   */
  std::optional<int64_t>
  integer(std::string_view value) {
    int64_t res = 0;
    const auto [ptr, error] = std::from_chars(value.data(), value.data() + value.size(), res);
    if(error != std::errc() || ptr != value.data() + value.size()) {
      return std::nullopt;
    }
    return res;
  }

  /*!
   * Raise a driver exception
   *
   * \param raise the driver exception
   * \param message the message
   * \param fatal \c true when the connection is not usable
   */
  [[noreturn]] void
  raiseError(anch::redis::Raise raise, const std::string& message, bool fatal) {
    raise(message, fatal);
    std::terminate();  // raise has to throw
  }

  /*!
   * Parameter value
   *
   * \param parameters the parameters
   * \param key the key
   *
   * \return the value, if any
   */
  std::optional<std::string_view>
  parameter(const std::map<std::string, std::string, std::less<>>& parameters, std::string_view key) {
    auto iter = parameters.find(key);
    if(iter == parameters.end()) {
      return std::nullopt;
    }
    return std::string_view(iter->second);
  }

}

// Endpoint +
std::string
Endpoint::name() const {
  return host + ':' + std::to_string(port);
}

Endpoint
anch::redis::endpointOf(const std::string& context, const std::map<std::string, std::string, std::less<>>& parameters,
			const anch::log::Logger& logger, Raise raise) {
  Endpoint endpoint;
  const std::string url(parameter(parameters, "url").value_or("redis://localhost:6379/0"));
  const auto invalid = [&context, &url, raise](std::string_view why) {
    raiseError(raise, context + ": invalid URL " + url + " (" + std::string(why) + ')', false);
  };
  const auto error = [&context, raise](const std::string& message) {
    raiseError(raise, context + ": " + message, false);
  };
  const bool secure = url.starts_with("rediss://");
  if(!secure && !url.starts_with("redis://")) {
    invalid("redis:// or rediss:// expected");
  }
  std::string_view rest = std::string_view(url).substr(secure ? 9 : 8);
  const std::size_t slash = rest.find('/');
  std::string_view authority = rest.substr(0, slash);
  std::string_view path = (slash == std::string_view::npos) ? std::string_view() : rest.substr(slash + 1);
  try {
    const std::size_t at = authority.rfind('@');
    if(at != std::string_view::npos) {
      std::string_view credentials = authority.substr(0, at);
      const std::size_t colon = credentials.find(':');
      if(colon == std::string_view::npos) {
	endpoint.password = percentDecode(credentials);
      } else {
	if(colon > 0) {
	  endpoint.user = percentDecode(credentials.substr(0, colon));
	}
	endpoint.password = percentDecode(credentials.substr(colon + 1));
      }
      authority = authority.substr(at + 1);
    }
  } catch(const std::invalid_argument& decodeError) {
    invalid(decodeError.what());
  }
  const std::size_t colon = authority.rfind(':');
  endpoint.host = std::string(authority.substr(0, colon));
  if(colon != std::string_view::npos) {
    std::optional<int64_t> port = integer(authority.substr(colon + 1));
    if(!port || *port < 1 || *port > 65535) {
      invalid("port");
    }
    endpoint.port = static_cast<uint16_t>(*port);
  }
  if(endpoint.host.empty()) {
    invalid("host");
  }
  if(!path.empty()) {
    std::optional<int64_t> database = integer(path);
    if(!database || *database < 0) {
      invalid("database");
    }
    endpoint.database = *database;
  }
  // TLS +
  if(!secure) {
    for(const auto& [key, value] : parameters) {
      if(key.starts_with("tls-")) {
	error(key + " needs a rediss URL");
      }
    }
    return endpoint;
  }
  anch::crypto::TlsOptions options;
  options.ca = parameter(parameters, "tls-ca").value_or("");
  options.certificate = parameter(parameters, "tls-cert").value_or("");
  options.key = parameter(parameters, "tls-key").value_or("");
  if(std::optional<std::string_view> password = parameter(parameters, "tls-key-password")) {
    options.keyPassword = std::string(*password);
  }
  const std::string_view verify = parameter(parameters, "tls-verify").value_or("true");
  if(verify != "true" && verify != "false") {
    error("invalid tls-verify '" + std::string(verify) + "'");
  }
  options.verify = (verify == "true");
  if(options.certificate.empty() != options.key.empty()) {
    error("tls-cert and tls-key go together");
  }
  if(options.keyPassword && options.key.empty()) {
    error("tls-key-password needs tls-key");
  }
  if(!options.verify) {
    logger.warn(context, ": server certificate is not checked (tls-verify=false)");
  }
  try {
    endpoint.tls = anch::crypto::TlsContext::client(options);
  } catch(const anch::crypto::TlsException& tlsError) {
    error(std::string("invalid TLS configuration: ") + tlsError.what());
  }
  // TLS -
  return endpoint;
}
// Endpoint -

// Replies +
void
anch::redis::ReplyDeleter::operator()(redisReply* reply) const noexcept {
  if(reply != NULL) {
    freeReplyObject(reply);
  }
}

std::string_view
anch::redis::text(const redisReply* reply) {
  return (reply->str == NULL) ? std::string_view() : std::string_view(reply->str, reply->len);
}

void
anch::redis::ReaderDeleter::operator()(redisReader* reader) const noexcept {
  redisReaderFree(reader);
}
// Replies -

// Link +
Link::Link(std::shared_ptr<const Endpoint> endpoint, std::chrono::milliseconds timeout, Raise raise):
  _endpoint(std::move(endpoint)), _raise(raise), _socket(), _tls(), _reader(redisReaderCreate()), _broken(false) {
  if(!_reader) {
    this->raise("Redis connection: out of memory", true);
  }
  try {
    anch::network::Socket socket = anch::network::Socket::connect(_endpoint->host, _endpoint->port,
								  anch::network::SocketType::TCP);
    socket.setReceiveTimeout(timeout);
    socket.setSendTimeout(timeout);
    if(_endpoint->tls) {
      _tls = anch::network::TlsSocket(_endpoint->tls, std::move(socket), _endpoint->host);
    } else {
      _socket = std::move(socket);
    }
  } catch(const std::exception& error) {
    this->raise("Unable to connect to Redis server " + _endpoint->name() + ": " + error.what(), true);
  }
  if(_endpoint->password) {
    if(_endpoint->user) {
      call({"AUTH", *_endpoint->user, *_endpoint->password});
    } else {
      call({"AUTH", *_endpoint->password});
    }
  }
  if(_endpoint->database != 0) {
    call({"SELECT", std::to_string(_endpoint->database)});
  }
}

void
Link::timeout(std::chrono::milliseconds delay) {
  try {
    if(_endpoint->tls) {
      _tls.setReceiveTimeout(delay);
    } else {
      _socket.setReceiveTimeout(delay);
    }
  } catch(const anch::network::IOException& error) {
    raise(std::string("Redis connection: unable to set timeout: ") + error.what(), true);
  }
}

Reply
Link::send(const Command& command) {
  std::vector<Reply> replies = pipeline({command});
  return std::move(replies.front());
}

Reply
Link::call(const Command& command) {
  Reply reply = send(command);
  if(reply->type == REDIS_REPLY_ERROR) {
    raise("Redis " + command.front() + ": " + std::string(text(reply.get())), false);
  }
  return reply;
}

std::vector<Reply>
Link::pipeline(const std::vector<Command>& commands) {
  if(_broken) {
    raise("Redis connection to " + _endpoint->name() + " is broken", true);
  }
  std::string data;
  for(const Command& command : commands) {
    data += format(command);
  }
  std::vector<Reply> res;
  try {
    write(data);
    for(const Command& command : commands) {
      res.push_back(read(command.front()));
    }
  } catch(const anch::network::IOException& error) {
    fail(commands.front().front(), error.code() == std::errc::resource_unavailable_try_again
	 ? std::string("no reply") : std::string(error.what()));
  }
  return res;
}

bool
Link::isValid() const {
  return !_broken;
}

void
Link::raise(const std::string& message, bool fatal) const {
  raiseError(_raise, message, fatal);
}

std::string
Link::format(const Command& command) const {
  std::vector<const char*> argv;
  std::vector<std::size_t> lengths;
  for(const std::string& arg : command) {
    argv.push_back(arg.data());
    lengths.push_back(arg.size());
  }
  char* buffer = NULL;
  const long long size = redisFormatCommandArgv(&buffer, static_cast<int>(argv.size()), argv.data(), lengths.data());
  if(size < 0 || buffer == NULL) {
    raise("Redis " + command.front() + ": unable to format command", false);
  }
  std::string res(buffer, static_cast<std::size_t>(size));
  redisFreeCommand(buffer);
  return res;
}

void
Link::write(const std::string& data) {
  if(_endpoint->tls) {
    _tls.sendAll(data.data(), data.size());
  } else {
    _socket.sendAll(data.data(), data.size());
  }
}

Reply
Link::read(const std::string& command) {
  char buffer[16384];
  while(true) {
    void* reply = NULL;
    if(redisReaderGetReply(_reader.get(), &reply) != REDIS_OK) {
      fail(command, std::string("invalid reply: ") + _reader->errstr);
    }
    if(reply != NULL) {
      return Reply(static_cast<redisReply*>(reply));
    }
    const std::size_t size = _endpoint->tls ? _tls.receive(buffer, sizeof(buffer))
      : _socket.receive(buffer, sizeof(buffer));
    if(size == 0) {
      fail(command, "connection closed by server");
    }
    if(redisReaderFeed(_reader.get(), buffer, size) != REDIS_OK) {
      fail(command, std::string("invalid reply: ") + _reader->errstr);
    }
  }
}

void
Link::fail(const std::string& command, const std::string& message) {
  _broken = true;
  raise("Redis connection to " + _endpoint->name() + " (" + command + "): " + message, true);
}
// Link -

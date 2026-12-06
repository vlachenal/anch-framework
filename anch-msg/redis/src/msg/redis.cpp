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
#include "msg/redis.hpp"

#include "msg/msgException.hpp"
#include "msg/receiver.hpp"
#include "msg/session.hpp"

#include "crypto/tls.hpp"
#include "log/loggerFactory.hpp"
#include "network/ioException.hpp"
#include "network/socket.hpp"
#include "network/tlsSocket.hpp"

#include <hiredis/hiredis.h>

#include <unistd.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <deque>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

using anch::msg::Capability;
using anch::msg::ConnectionConfiguration;
using anch::msg::MsgException;

namespace anch::msg::redis::detail {

  /*! Field: message body */
  constexpr std::string_view BODY_FIELD = "body";

  /*! Field: content type */
  constexpr std::string_view CONTENT_TYPE_FIELD = "content-type";

  /*! Field: message identifier */
  constexpr std::string_view ID_FIELD = "x-anch-id";

  /*! Field: sending instant in nanoseconds */
  constexpr std::string_view TIMESTAMP_FIELD = "x-anch-timestamp";

  /*! Field: correlation identifier */
  constexpr std::string_view CORRELATION_FIELD = "x-anch-correlation-id";

  /*! Field: reply destination description (\c queue:name or \c topic:name ) */
  constexpr std::string_view REPLY_TO_FIELD = "x-anch-reply-to";

  /*! Field: ordering key */
  constexpr std::string_view GROUP_KEY_FIELD = "x-anch-group-key";

  /*! Field: expiration instant in milliseconds since epoch */
  constexpr std::string_view EXPIRATION_FIELD = "x-anch-expiration";

  /*! Field: stream of a dead letter message */
  constexpr std::string_view DEAD_LETTER_STREAM_FIELD = "x-anch-dead-letter-stream";

  /*! Field: entry identifier of a dead letter message */
  constexpr std::string_view DEAD_LETTER_ID_FIELD = "x-anch-dead-letter-id";

  /*! Prefix of the AnCH fields, which are not message properties */
  constexpr std::string_view RESERVED_PREFIX = "x-anch-";

  /*! Consumer group of queues */
  constexpr std::string_view QUEUE_GROUP = "anch.queue";

  /*! Waiting time of commands answers (blocking reads: their delay more this one) */
  constexpr std::chrono::milliseconds COMMAND_TIMEOUT{30000};

  /*! Longest delay between two reclaims of messages of stopped consumers (compatible commands) */
  constexpr std::chrono::milliseconds CLAIM_PERIOD{1000};

  /*!
   * Driver logger
   *
   * \return the logger
   */
  const anch::log::Logger&
  logger() {
    return anch::log::LoggerFactory::getLogger("anch::msg::redis");
  }

  /*!
   * \c true when a field is not a message property
   *
   * \param name the field name
   *
   * \return \c true for body, content type and AnCH fields
   */
  bool
  reserved(std::string_view name) {
    return name == BODY_FIELD || name == CONTENT_TYPE_FIELD || name.starts_with(RESERVED_PREFIX);
  }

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
   * Integer parameter
   *
   * \param configuration the configuration
   * \param key the parameter key
   * \param defaultValue the default value
   * \param min the minimum value
   * \param max the maximum value
   *
   * \return the value
   */
  int64_t
  integer(const ConnectionConfiguration& configuration, std::string_view key, int64_t defaultValue, int64_t min,
	  int64_t max) {
    std::optional<std::string_view> value = configuration.parameter(key);
    if(!value) {
      return defaultValue;
    }
    std::optional<int64_t> res = integer(*value);
    if(!res || *res < min || *res > max) {
      throw MsgException("Messaging configuration " + configuration.name + ": invalid " + std::string(key) + " '"
			 + std::string(*value) + "'");
    }
    return *res;
  }

  /*!
   * Redis connection settings
   */
  struct Settings {
    /*! Configuration name */
    std::string name;
    /*! Server host */
    std::string host;
    /*! Server port */
    uint16_t port = 6379;
    /*! User (ACL) */
    std::optional<std::string> user;
    /*! Password */
    std::optional<std::string> password;
    /*! Database */
    int64_t database = 0;
    /*! Streams keys prefix */
    std::string keyPrefix;
    /*! Dead letter stream */
    std::string deadLetterStream;
    /*! Delay after which a message which is not acknowledged is delivered to another consumer */
    std::chrono::milliseconds claimIdle{30000};
    /*! Approximate maximum length of streams */
    std::optional<int64_t> maxLength;
    /*! Messages read at once */
    int64_t prefetch = 10;
    /*! Consumers names prefix */
    std::string consumer;
    /*! Commands of Redis 6.2 and Valkey only */
    bool compatible = false;
    /*! TLS context (\c rediss:// ), \c nullptr without TLS */
    std::shared_ptr<const anch::crypto::TlsContext> tls;

    /*!
     * Read settings
     *
     * \param configuration the connection configuration
     *
     * \return the settings
     */
    static Settings of(const ConnectionConfiguration& configuration) {
      Settings settings;
      settings.name = configuration.name;
      const std::string url(configuration.parameter("url").value_or("redis://localhost:6379/0"));
      const auto invalid = [&configuration, &url](std::string_view why) {
	return MsgException("Messaging configuration " + configuration.name + ": invalid URL " + url + " ("
			    + std::string(why) + ')');
      };
      const bool secure = url.starts_with("rediss://");
      if(!secure && !url.starts_with("redis://")) {
	throw invalid("redis:// or rediss:// expected");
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
	    settings.password = percentDecode(credentials);
	  } else {
	    if(colon > 0) {
	      settings.user = percentDecode(credentials.substr(0, colon));
	    }
	    settings.password = percentDecode(credentials.substr(colon + 1));
	  }
	  authority = authority.substr(at + 1);
	}
      } catch(const std::invalid_argument& error) {
	throw invalid(error.what());
      }
      const std::size_t colon = authority.rfind(':');
      settings.host = std::string(authority.substr(0, colon));
      if(colon != std::string_view::npos) {
	std::optional<int64_t> port = integer(authority.substr(colon + 1));
	if(!port || *port < 1 || *port > 65535) {
	  throw invalid("port");
	}
	settings.port = static_cast<uint16_t>(*port);
      }
      if(settings.host.empty()) {
	throw invalid("host");
      }
      if(!path.empty()) {
	std::optional<int64_t> database = integer(path);
	if(!database || *database < 0) {
	  throw invalid("database");
	}
	settings.database = *database;
      }
      settings.keyPrefix = configuration.parameter("key-prefix").value_or("");
      settings.deadLetterStream = configuration.parameter("dead-letter-stream").value_or("anch.msg.dead-letter");
      settings.claimIdle = std::chrono::milliseconds(integer(configuration, "claim-idle", 30000, 1, INT32_MAX));
      if(configuration.parameter("max-length")) {
	settings.maxLength = integer(configuration, "max-length", 0, 1, INT64_MAX);
      }
      settings.prefetch = integer(configuration, "prefetch", 10, 1, 65535);
      if(std::optional<std::string_view> consumer = configuration.parameter("consumer")) {
	settings.consumer = std::string(*consumer);
      } else {
	char host[256] = {};
	if(::gethostname(host, sizeof(host) - 1) != 0) {
	  host[0] = '\0';
	}
	settings.consumer = std::string(host) + '.' + std::to_string(::getpid());
      }
      std::string_view commands = configuration.parameter("commands").value_or("auto");
      if(commands != "auto" && commands != "compatible") {
	throw MsgException("Messaging configuration " + configuration.name + ": invalid commands '"
			   + std::string(commands) + "' (auto or compatible)");
      }
      settings.compatible = (commands == "compatible");
      settings.tls = tlsContext(configuration, secure);
      return settings;
    }

    /*!
     * TLS context of a rediss:// URL (parameters tls-ca, tls-cert, tls-key, tls-key-password, tls-verify)
     *
     * \param configuration the connection configuration
     * \param secure \c true for a TLS URL
     *
     * \return the context, \c nullptr without TLS
     */
    static std::shared_ptr<const anch::crypto::TlsContext> tlsContext(const ConnectionConfiguration& configuration,
								       bool secure) {
      const auto error = [&configuration](const std::string& message) {
	return MsgException("Messaging configuration " + configuration.name + ": " + message);
      };
      if(!secure) {
	for(const auto& [key, value] : configuration.parameters) {
	  if(key.starts_with("tls-")) {
	    throw error(key + " needs a rediss URL");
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
      const std::string_view verify = configuration.parameter("tls-verify").value_or("true");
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
	logger().warn("Messaging configuration ", configuration.name,
		      ": server certificate is not checked (tls-verify=false)");
      }
      try {
	return anch::crypto::TlsContext::client(options);
      } catch(const anch::crypto::TlsException& tlsError) {
	throw error(std::string("invalid TLS configuration: ") + tlsError.what());
      }
    }

    /*!
     * Stream key
     *
     * \param name the queue or topic name
     *
     * \return the key
     */
    std::string key(std::string_view name) const {
      return keyPrefix + std::string(name);
    }
  };

  /*!
   * Commands of the server which are used when they are available
   */
  struct Features {
    /*! \c XACKDEL (Redis 8.2, Valkey 9.0) */
    bool ackDelete = false;
    /*! \c XNACK (Redis 8.8) and \c XREADGROUP \c CLAIM (Redis 8.4) */
    bool nack = false;
  };

  /*! Command: arguments */
  using Command = std::vector<std::string>;

  /*!
   * hiredis reply deleter
   */
  struct ReplyDeleter {
    /*!
     * Free a reply
     *
     * \param reply the reply
     */
    void operator()(redisReply* reply) const noexcept {
      if(reply != NULL) {
	freeReplyObject(reply);
      }
    }
  };

  /*! Command reply */
  using Reply = std::unique_ptr<redisReply, ReplyDeleter>;

  /*!
   * Reply text
   *
   * \param reply the reply
   *
   * \return the text
   */
  std::string_view
  text(const redisReply* reply) {
    return (reply->str == NULL) ? std::string_view() : std::string_view(reply->str, reply->len);
  }

  /*!
   * hiredis reader deleter
   */
  struct ReaderDeleter {
    /*!
     * Free a reader
     *
     * \param reader the reader
     */
    void operator()(redisReader* reader) const noexcept {
      redisReaderFree(reader);
    }
  };

  /*!
   * One Redis connection: TCP or TLS socket of anch-network ; commands formatted and replies parsed by hiredis
   */
  class Link {
  private:
    /*! Settings */
    std::shared_ptr<const Settings> _settings;
    /*! Socket (without TLS) */
    anch::network::Socket _socket;
    /*! TLS connection (rediss://) */
    anch::network::TlsSocket _tls;
    /*! Replies parser */
    std::unique_ptr<redisReader, ReaderDeleter> _reader;
    /*! \c true after a connection error: replies of the server can not be matched with commands anymore */
    bool _broken;

  public:
    /*!
     * \ref Link constructor: connects, authenticates and selects the database
     *
     * \param settings the settings
     */
    explicit Link(std::shared_ptr<const Settings> settings):
      _settings(std::move(settings)), _socket(), _tls(), _reader(redisReaderCreate()), _broken(false) {
      if(!_reader) {
	throw MsgException("Redis connection: out of memory", true);
      }
      try {
	if(_settings->tls) {
	  anch::network::Socket socket = anch::network::Socket::connect(_settings->host, _settings->port,
									anch::network::SocketType::TCP);
	  socket.setReceiveTimeout(COMMAND_TIMEOUT);
	  socket.setSendTimeout(COMMAND_TIMEOUT);
	  _tls = anch::network::TlsSocket(_settings->tls, std::move(socket), _settings->host);
	} else {
	  _socket = anch::network::Socket::connect(_settings->host, _settings->port,
						   anch::network::SocketType::TCP);
	  _socket.setSendTimeout(COMMAND_TIMEOUT);
	}
	timeout(COMMAND_TIMEOUT);
      } catch(const std::exception& error) {
	throw MsgException("Unable to connect to Redis server " + _settings->host + ':' + std::to_string(_settings->port)
			   + ": " + error.what(), true);
      }
      if(_settings->password) {
	if(_settings->user) {
	  call({"AUTH", *_settings->user, *_settings->password});
	} else {
	  call({"AUTH", *_settings->password});
	}
      }
      if(_settings->database != 0) {
	call({"SELECT", std::to_string(_settings->database)});
      }
    }

    Link(const Link&) = delete;

    /*!
     * Set the answers waiting time
     *
     * \param delay the delay
     */
    void timeout(std::chrono::milliseconds delay) {
      try {
	if(_settings->tls) {
	  _tls.setReceiveTimeout(delay);
	} else {
	  _socket.setReceiveTimeout(delay);
	}
      } catch(const anch::network::IOException& error) {
	throw MsgException(std::string("Redis connection: unable to set timeout: ") + error.what(), true);
      }
    }

    /*!
     * Send a command
     *
     * \param command the command
     *
     * \return the reply, which can be an error
     */
    Reply send(const Command& command) {
      std::vector<Reply> replies = pipeline({command});
      return std::move(replies.front());
    }

    /*!
     * Send a command which has to succeed
     *
     * \param command the command
     *
     * \return the reply
     */
    Reply call(const Command& command) {
      Reply reply = send(command);
      if(reply->type == REDIS_REPLY_ERROR) {
	throw MsgException("Redis " + command.front() + ": " + std::string(text(reply.get())));
      }
      return reply;
    }

    /*!
     * Send commands at once
     *
     * \param commands the commands
     *
     * \return their replies
     */
    std::vector<Reply> pipeline(const std::vector<Command>& commands) {
      if(_broken) {
	throw MsgException("Redis connection to " + _settings->host + ':' + std::to_string(_settings->port)
			   + " is broken", true);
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

  private:
    /*!
     * Format a command (RESP)
     *
     * \param command the command
     *
     * \return the command bytes
     */
    std::string format(const Command& command) const {
      std::vector<const char*> argv;
      std::vector<std::size_t> lengths;
      for(const std::string& arg : command) {
	argv.push_back(arg.data());
	lengths.push_back(arg.size());
      }
      char* buffer = NULL;
      const long long size = redisFormatCommandArgv(&buffer, static_cast<int>(argv.size()), argv.data(),
						    lengths.data());
      if(size < 0 || buffer == NULL) {
	throw MsgException("Redis " + command.front() + ": unable to format command");
      }
      std::string res(buffer, static_cast<std::size_t>(size));
      redisFreeCommand(buffer);
      return res;
    }

    /*!
     * Send bytes
     *
     * \param data the bytes
     */
    void write(const std::string& data) {
      if(_settings->tls) {
	_tls.sendAll(data.data(), data.size());
      } else {
	_socket.sendAll(data.data(), data.size());
      }
    }

    /*!
     * Read the next reply
     *
     * \param command the command name (errors)
     *
     * \return the reply
     */
    Reply read(const std::string& command) {
      char buffer[16384];
      while(true) {
	void* reply = NULL;
	if(redisReaderGetReply(_reader.get(), &reply) != REDIS_OK) {
	  fail(command, std::string("invalid reply: ") + _reader->errstr);
	}
	if(reply != NULL) {
	  return Reply(static_cast<redisReply*>(reply));
	}
	const std::size_t size = _settings->tls ? _tls.receive(buffer, sizeof(buffer))
	  : _socket.receive(buffer, sizeof(buffer));
	if(size == 0) {
	  fail(command, "connection closed by server");
	}
	if(redisReaderFeed(_reader.get(), buffer, size) != REDIS_OK) {
	  fail(command, std::string("invalid reply: ") + _reader->errstr);
	}
      }
    }

    /*!
     * Raise a fatal exception: the connection is not usable anymore
     *
     * \param command the command name
     * \param message the error message
     */
    [[noreturn]] void fail(const std::string& command, const std::string& message) {
      _broken = true;
      throw MsgException("Redis connection to " + _settings->host + ':' + std::to_string(_settings->port) + " ("
			 + command + "): " + message, true);
    }
  };

  /*!
   * Stream entry
   */
  struct Entry {
    /*! Entry identifier */
    std::string id;
    /*! Fields (the first one of each name) */
    std::map<std::string, std::string, std::less<>> fields;
    /*! Delivery count */
    uint32_t deliveries = 1;
  };

  /*!
   * Delivery count from a counter
   *
   * \param value the counter
   *
   * \return the count, bounded
   */
  uint32_t
  count(long long value) {
    if(value < 1) {
      return 1;
    }
    return value >= UINT32_MAX ? UINT32_MAX - 1 : static_cast<uint32_t>(value);
  }

  /*!
   * Parse an entry of a stream reply
   *
   * \param reply the entry reply (identifier, fields [, idle time, previous deliveries])
   *
   * \return the entry, nothing when it has been deleted
   */
  std::optional<Entry>
  parse(const redisReply* reply) {
    if(reply->type != REDIS_REPLY_ARRAY || reply->elements < 2 || reply->element[1]->type != REDIS_REPLY_ARRAY) {
      return std::nullopt;
    }
    Entry entry;
    entry.id = std::string(text(reply->element[0]));
    const redisReply* fields = reply->element[1];
    for(std::size_t i = 0 ; i + 1 < fields->elements ; i += 2) {
      entry.fields.emplace(text(fields->element[i]), text(fields->element[i + 1]));
    }
    if(reply->elements >= 4 && reply->element[3]->type == REDIS_REPLY_INTEGER) {
      // XREADGROUP CLAIM: previous deliveries
      entry.deliveries = count(reply->element[3]->integer + 1);
    }
    return entry;
  }

  /*!
   * Milliseconds since epoch
   *
   * \param time the instant
   *
   * \return the milliseconds
   */
  int64_t
  millis(std::chrono::system_clock::time_point time) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(time.time_since_epoch()).count();
  }

  /*!
   * Fields of a message
   *
   * \param message the message
   * \param options the sending options
   *
   * \return the fields
   *
   * \throw anch::msg::MsgException when a property name is reserved
   */
  std::vector<std::pair<std::string, std::string>>
  encode(const anch::msg::Message& message, const anch::msg::SendOptions& options) {
    std::vector<std::pair<std::string, std::string>> fields;
    fields.emplace_back(BODY_FIELD, message.getBody());
    fields.emplace_back(CONTENT_TYPE_FIELD, message.getContentType().toString());
    fields.emplace_back(ID_FIELD, std::string(message.getId()));
    const auto time = static_cast<std::chrono::system_clock::time_point>(message.getTimestamp());
    fields.emplace_back(TIMESTAMP_FIELD,
			std::to_string(std::chrono::duration_cast<std::chrono::nanoseconds>(time.time_since_epoch())
				       .count()));
    if(message.getCorrelationId()) {
      fields.emplace_back(CORRELATION_FIELD, *message.getCorrelationId());
    }
    if(message.getReplyTo()) {
      fields.emplace_back(REPLY_TO_FIELD, anch::msg::toString(*message.getReplyTo()));
    }
    if(message.getGroupKey()) {
      fields.emplace_back(GROUP_KEY_FIELD, *message.getGroupKey());
    }
    if(options.timeToLive) {
      fields.emplace_back(EXPIRATION_FIELD, std::to_string(millis(std::chrono::system_clock::now())
							     + options.timeToLive->count()));
    }
    for(const auto& [name, value] : message.getProperties()) {
      if(reserved(name)) {
	throw MsgException("Message property name '" + name + "' is reserved by the Redis driver");
      }
      fields.emplace_back(name, value);
    }
    return fields;
  }

  /*!
   * \c XADD command
   *
   * \param settings the settings
   * \param key the stream key
   * \param fields the fields
   *
   * \return the command
   */
  template<typename F>
  Command
  add(const Settings& settings, const std::string& key, const F& fields) {
    Command command{"XADD", key};
    if(settings.maxLength) {
      command.insert(command.end(), {"MAXLEN", "~", std::to_string(*settings.maxLength)});
    }
    command.emplace_back("*");
    for(const auto& [name, value] : fields) {
      command.emplace_back(name);
      command.emplace_back(value);
    }
    return command;
  }

  /*!
   * Received entry
   */
  struct Record {
    /*! Message */
    anch::msg::Message message;
    /*! \c true when the message has expired */
    bool expired = false;
  };

  /*!
   * Decode an entry
   *
   * \param entry the entry
   *
   * \return the message
   */
  Record
  decode(const Entry& entry) {
    const auto field = [&entry](std::string_view name) -> std::optional<std::string_view> {
      auto iter = entry.fields.find(name);
      if(iter == entry.fields.end()) {
	return std::nullopt;
      }
      return iter->second;
    };
    std::optional<anch::codec::MediaType> contentType;
    if(std::optional<std::string_view> type = field(CONTENT_TYPE_FIELD)) {
      contentType = anch::codec::MediaType::parse(*type);
    }
    Record res{anch::msg::Message(std::string(field(BODY_FIELD).value_or("")),
				  contentType.value_or(anch::codec::MediaType("application", "octet-stream")))};
    anch::msg::Message& message = res.message;
    if(std::optional<std::string_view> id = field(ID_FIELD)) {
      try {
	message.setId(anch::UUID(std::string(*id)));
      } catch(const std::invalid_argument&) {
	// Not sent by AnCH: identifier is not a UUID
      }
    }
    if(std::optional<std::string_view> nanos = field(TIMESTAMP_FIELD); nanos && integer(*nanos)) {
      message.setTimestamp(anch::date::DateTime(std::chrono::system_clock::time_point(
	std::chrono::duration_cast<std::chrono::system_clock::duration>(std::chrono::nanoseconds(*integer(*nanos))))));
    } else if(std::optional<int64_t> millis = integer(std::string_view(entry.id).substr(0, entry.id.find('-')))) {
      // Entry identifier: milliseconds since epoch
      message.setTimestamp(anch::date::DateTime(std::chrono::system_clock::time_point(
	std::chrono::duration_cast<std::chrono::system_clock::duration>(std::chrono::milliseconds(*millis)))));
    }
    if(std::optional<std::string_view> correlation = field(CORRELATION_FIELD)) {
      message.setCorrelationId(std::string(*correlation));
    }
    if(std::optional<std::string_view> replyTo = field(REPLY_TO_FIELD)) {
      if(replyTo->starts_with("topic:")) {
	message.setReplyTo(anch::msg::Topic{std::string(replyTo->substr(6))});
      } else {
	message.setReplyTo(anch::msg::Queue{std::string(replyTo->starts_with("queue:") ? replyTo->substr(6) : *replyTo)});
      }
    }
    if(std::optional<std::string_view> group = field(GROUP_KEY_FIELD)) {
      message.setGroupKey(std::string(*group));
    }
    for(const auto& [name, value] : entry.fields) {
      if(!reserved(name)) {
	message.setProperty(name, value);
      }
    }
    if(std::optional<std::string_view> expiration = field(EXPIRATION_FIELD); expiration && integer(*expiration)) {
      res.expired = *integer(*expiration) <= millis(std::chrono::system_clock::now());
    }
    return res;
  }

  class RedisReceiver;

  /*!
   * State of a session, shared with its receivers: connection and transaction
   */
  struct SessionState {
    /*! Settings */
    std::shared_ptr<const Settings> settings;
    /*! Commands of the server */
    Features features;
    /*! Connection */
    Link link;
    /*! \c true for a transacted session */
    bool transacted;
    /*! Commands of the current transaction */
    std::vector<Command> pending;
    /*! Messages acknowledged in the current transaction (delivered again on rollback) */
    std::vector<std::pair<RedisReceiver*, Entry>> acknowledged;
    /*! Open receivers */
    std::set<RedisReceiver*> receivers;

    /*!
     * \ref SessionState constructor
     *
     * \param config the settings
     * \param serverFeatures the commands of the server
     * \param isTransacted \c true for a transacted session
     */
    SessionState(std::shared_ptr<const Settings> config, Features serverFeatures, bool isTransacted):
      settings(config), features(serverFeatures), link(config), transacted(isTransacted), pending(), acknowledged(),
      receivers() {
      // Nothing to do
    }

    /*!
     * Execute commands atomically (\c MULTI / \c EXEC )
     *
     * \param commands the commands
     */
    void execute(const std::vector<Command>& commands) {
      std::vector<Command> transaction{{"MULTI"}};
      transaction.insert(transaction.end(), commands.begin(), commands.end());
      transaction.push_back({"EXEC"});
      std::vector<Reply> replies = link.pipeline(transaction);
      for(std::size_t i = 0 ; i + 1 < replies.size() ; ++i) {
	if(replies[i]->type == REDIS_REPLY_ERROR) {
	  const std::string error(text(replies[i].get()));
	  // Refused command: EXEC aborts the transaction
	  throw MsgException("Redis transaction: " + transaction[i].front() + ": " + error);
	}
      }
      const redisReply* exec = replies.back().get();
      if(exec->type != REDIS_REPLY_ARRAY) {
	throw MsgException("Redis transaction: " + std::string(text(exec)));
      }
      for(std::size_t i = 0 ; i < exec->elements ; ++i) {
	if(exec->element[i]->type == REDIS_REPLY_ERROR) {
	  // Redis does not roll back executed commands
	  throw MsgException("Redis transaction: " + commands[i].front() + ": " + std::string(text(exec->element[i])));
	}
      }
    }
  };

  /*!
   * Redis receiver: consumer of a group
   */
  class RedisReceiver: public anch::msg::Receiver {
  private:
    /*! Session state */
    std::shared_ptr<SessionState> _state;
    /*! Stream key */
    std::string _key;
    /*! Consumer group */
    std::string _group;
    /*! Consumer name */
    std::string _consumer;
    /*! \c true for a temporary subscription (group deleted when the receiver is closed) */
    bool _temporary;
    /*! Read entries which are not delivered yet */
    std::deque<Entry> _buffer;
    /*! Delivered entries which are not acknowledged */
    std::map<std::string, Entry, std::less<>> _outstanding;
    /*! Next reclaim of messages of stopped consumers (compatible commands) */
    std::chrono::steady_clock::time_point _nextClaim;
    /*! Reclaim cursor */
    std::string _claimCursor;

  public:
    /*!
     * \ref RedisReceiver constructor: creates the consumer group when it does not exist
     *
     * \param state the session state
     * \param source the source
     * \param acknowledge the acknowledgement mode
     * \param key the stream key
     * \param group the consumer group
     * \param start where a new group starts (\c 0 or \c $ )
     * \param temporary \c true for a temporary subscription
     */
    RedisReceiver(std::shared_ptr<SessionState> state, const anch::msg::Source& source,
		  anch::msg::Acknowledge acknowledge, std::string key, std::string group, std::string_view start,
		  bool temporary):
      anch::msg::Receiver(source, acknowledge, anch::msg::redis::capabilities()), _state(std::move(state)),
      _key(std::move(key)), _group(std::move(group)),
      _consumer(_state->settings->consumer + '.' + std::string(anch::UUID::random()).substr(0, 8)),
      _temporary(temporary), _buffer(), _outstanding(), _nextClaim(), _claimCursor("0-0") {
      Reply reply = _state->link.send({"XGROUP", "CREATE", _key, _group, std::string(start), "MKSTREAM"});
      if(reply->type == REDIS_REPLY_ERROR && !text(reply.get()).starts_with("BUSYGROUP")) {
	throw MsgException("Unable to create Redis consumer group " + _group + " of stream " + _key + ": "
			   + std::string(text(reply.get())));
      }
      _state->receivers.insert(this);
    }

    /*!
     * \ref RedisReceiver destructor
     */
    ~RedisReceiver() noexcept override {
      close();
    }

    /*!
     * Deliver again a message (rejected, or acknowledged in a rolled back transaction)
     *
     * \param entry the entry
     */
    void redeliver(Entry entry) {
      if(_state->features.nack) {
	// Given back to the group: delivered again at once, to any receiver
	_state->link.call({"XNACK", _key, _group, "FAIL", "IDS", "1", entry.id});
      } else {
	// Claimed again: delivery count of the server, delivered again by this receiver
	_state->link.call({"XCLAIM", _key, _group, _consumer, "0", entry.id});
	entry.deliveries = (entry.deliveries >= UINT32_MAX - 1) ? entry.deliveries : entry.deliveries + 1;
	_buffer.push_back(std::move(entry));
      }
    }

  protected:
    std::optional<anch::msg::Delivery> doReceive(std::chrono::milliseconds timeout) override {
      const auto deadline = std::chrono::steady_clock::now() + timeout;
      while(true) {
	while(!_buffer.empty()) {
	  Entry entry = std::move(_buffer.front());
	  _buffer.pop_front();
	  Record record = decode(entry);
	  if(record.expired) {
	    _state->link.call(acknowledgement(entry.id));
	    continue;
	  }
	  const uint32_t deliveries = entry.deliveries;
	  const std::string id = entry.id;
	  _outstanding.insert_or_assign(id, std::move(entry));
	  return makeDelivery(std::move(record.message), deliveries, id);
	}
	const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
	  deadline - std::chrono::steady_clock::now());
	fetch(std::max(remaining, std::chrono::milliseconds::zero()));
	if(_buffer.empty() && remaining.count() <= 0) {
	  return std::nullopt;
	}
      }
    }

    void doAcknowledge(const anch::msg::Delivery& delivery) override {
      auto iter = _outstanding.find(std::any_cast<const std::string&>(tokenOf(delivery)));
      if(iter == _outstanding.end()) {
	return;
      }
      Entry entry = std::move(iter->second);
      _outstanding.erase(iter);
      if(_state->transacted) {
	_state->pending.push_back(acknowledgement(entry.id));
	_state->acknowledged.emplace_back(this, std::move(entry));
      } else {
	_state->link.call(acknowledgement(entry.id));
      }
    }

    void doReject(const anch::msg::Delivery& delivery, bool requeue) override {
      auto iter = _outstanding.find(std::any_cast<const std::string&>(tokenOf(delivery)));
      if(iter == _outstanding.end()) {
	return;
      }
      Entry entry = std::move(iter->second);
      _outstanding.erase(iter);
      if(requeue) {
	redeliver(std::move(entry));
	return;
      }
      std::vector<std::pair<std::string, std::string>> fields(entry.fields.begin(), entry.fields.end());
      fields.emplace_back(DEAD_LETTER_STREAM_FIELD, _key);
      fields.emplace_back(DEAD_LETTER_ID_FIELD, entry.id);
      std::vector<Command> commands{add(*_state->settings, _state->settings->key(_state->settings->deadLetterStream),
					fields),
				    acknowledgement(entry.id)};
      if(_state->transacted) {
	_state->pending.insert(_state->pending.end(), commands.begin(), commands.end());
	_state->acknowledged.emplace_back(this, std::move(entry));
      } else {
	_state->execute(commands);
      }
    }

    void doClose() override {
      _state->receivers.erase(this);
      std::erase_if(_state->acknowledged, [this](const auto& acknowledged) { return acknowledged.first == this; });
      try {
	if(_state->features.nack && (!_outstanding.empty() || !_buffer.empty())) {
	  // Messages which are not processed are given back to the group, without counting a delivery
	  Command command{"XNACK", _key, _group, "SILENT", "IDS",
			  std::to_string(_outstanding.size() + _buffer.size())};
	  for(const auto& [id, entry] : _outstanding) {
	    command.push_back(id);
	  }
	  for(const Entry& entry : _buffer) {
	    command.push_back(entry.id);
	  }
	  _state->link.call(command);
	}
	_outstanding.clear();
	_buffer.clear();
	if(_temporary) {
	  _state->link.call({"XGROUP", "DESTROY", _key, _group});
	} else {
	  // Consumer deleted only without pending messages: DELCONSUMER drops them (compatible commands: claimed by other
	  // receivers after claim-idle)
	  Reply pending = _state->link.call({"XPENDING", _key, _group, "-", "+", "1", _consumer});
	  if(pending->type == REDIS_REPLY_ARRAY && pending->elements == 0) {
	    _state->link.call({"XGROUP", "DELCONSUMER", _key, _group, _consumer});
	  }
	}
      } catch(const MsgException& error) {
	logger().warn("Redis receiver of ", _key, " (group ", _group, ") not closed cleanly: ", error.what());
      }
    }

  private:
    /*!
     * Acknowledgement command
     *
     * \param id the entry identifier
     *
     * \return the command
     */
    Command acknowledgement(const std::string& id) const {
      if(_state->features.ackDelete) {
	// Entry deleted when every group has acknowledged it
	return {"XACKDEL", _key, _group, "ACKED", "IDS", "1", id};
      }
      return {"XACK", _key, _group, id};
    }

    /*!
     * Read entries
     *
     * \param timeout the waiting time
     */
    void fetch(std::chrono::milliseconds timeout) {
      if(!_state->features.nack && std::chrono::steady_clock::now() >= _nextClaim) {
	reclaim();
	_nextClaim = std::chrono::steady_clock::now() + std::min(_state->settings->claimIdle, CLAIM_PERIOD);
	if(!_buffer.empty()) {
	  return;
	}
      }
      Command command{"XREADGROUP", "GROUP", _group, _consumer, "COUNT", std::to_string(_state->settings->prefetch)};
      if(timeout.count() > 0) {
	command.insert(command.end(), {"BLOCK", std::to_string(timeout.count())});
      }
      if(_state->features.nack) {
	// Messages given back to the group or not acknowledged by a stopped consumer, then new messages
	command.insert(command.end(), {"CLAIM", std::to_string(_state->settings->claimIdle.count())});
      }
      command.insert(command.end(), {"STREAMS", _key, ">"});
      _state->link.timeout(COMMAND_TIMEOUT + timeout);
      Reply reply = _state->link.send(command);
      _state->link.timeout(COMMAND_TIMEOUT);
      if(reply->type == REDIS_REPLY_ERROR) {
	const std::string error(text(reply.get()));
	throw MsgException("Redis XREADGROUP of " + _key + " (group " + _group + "): " + error,
			   error.starts_with("NOGROUP"));
      }
      if(reply->type != REDIS_REPLY_ARRAY && reply->type != REDIS_REPLY_MAP) {
	return;
      }
      for(std::size_t i = 0 ; i < reply->elements ; ++i) {
	// RESP2: [key, entries] arrays
	const redisReply* stream = reply->element[i];
	if(stream->type != REDIS_REPLY_ARRAY || stream->elements < 2) {
	  continue;
	}
	const redisReply* entries = stream->element[1];
	for(std::size_t j = 0 ; j < entries->elements ; ++j) {
	  if(std::optional<Entry> entry = parse(entries->element[j])) {
	    _buffer.push_back(std::move(*entry));
	  }
	}
      }
    }

    /*!
     * Claim the messages which are not acknowledged by stopped consumers (compatible commands)
     */
    void reclaim() {
      Reply reply = _state->link.call({"XAUTOCLAIM", _key, _group, _consumer,
				       std::to_string(_state->settings->claimIdle.count()), _claimCursor, "COUNT",
				       std::to_string(_state->settings->prefetch)});
      if(reply->type != REDIS_REPLY_ARRAY || reply->elements < 2) {
	return;
      }
      _claimCursor = std::string(text(reply->element[0]));
      const redisReply* entries = reply->element[1];
      for(std::size_t i = 0 ; i < entries->elements ; ++i) {
	std::optional<Entry> entry = parse(entries->element[i]);
	if(!entry) {
	  continue;
	}
	// Delivery count of the server (incremented by the claim)
	Reply pending = _state->link.call({"XPENDING", _key, _group, entry->id, entry->id, "1"});
	if(pending->type == REDIS_REPLY_ARRAY && pending->elements == 1 && pending->element[0]->elements >= 4) {
	  entry->deliveries = count(pending->element[0]->element[3]->integer);
	}
	_buffer.push_back(std::move(*entry));
      }
    }
  };

  /*!
   * Redis session: one connection, shared by its receivers
   */
  class RedisSession: public anch::msg::Session {
  private:
    /*! Session state, shared with receivers */
    std::shared_ptr<SessionState> _state;

  public:
    /*!
     * \ref RedisSession constructor: connects to the server
     *
     * \param settings the settings
     * \param features the commands of the server
     * \param acknowledge the acknowledgement mode
     * \param transacted \c true for a transacted session
     */
    RedisSession(std::shared_ptr<const Settings> settings, Features features, anch::msg::Acknowledge acknowledge,
		 bool transacted):
      anch::msg::Session(acknowledge, transacted, anch::msg::redis::capabilities()),
      _state(std::make_shared<SessionState>(std::move(settings), features, transacted)) {
      // Nothing to do
    }

    /*!
     * \ref RedisSession destructor
     */
    ~RedisSession() noexcept override {
      close();
    }

  protected:
    void doSend(const anch::msg::Destination& destination, const anch::msg::Message& message,
		const anch::msg::SendOptions& options) override {
      const std::string name = std::visit([](const auto& value) { return value.name; }, destination);
      Command command = add(*_state->settings, _state->settings->key(name), encode(message, options));
      if(_state->transacted) {
	_state->pending.push_back(std::move(command));
      } else {
	_state->link.call(command);
      }
    }

    std::unique_ptr<anch::msg::Receiver> makeReceiver(const anch::msg::Source& source) override {
      if(const anch::msg::Queue* queue = std::get_if<anch::msg::Queue>(&source)) {
	return std::make_unique<RedisReceiver>(_state, source, getAcknowledge(), _state->settings->key(queue->name),
					       std::string(QUEUE_GROUP), "0", false);
      }
      const anch::msg::Subscription& subscription = std::get<anch::msg::Subscription>(source);
      if(subscription.name.empty()) {
	return std::make_unique<RedisReceiver>(_state, source, getAcknowledge(),
					       _state->settings->key(subscription.topic.name),
					       "anch.temporary." + std::string(anch::UUID::random()), "$", true);
      }
      if(!subscription.shared) {
	throw MsgException("Redis cannot ensure that subscription " + subscription.name + " to topic "
			   + subscription.topic.name + " has a single receiver: durable subscriptions are shared");
      }
      return std::make_unique<RedisReceiver>(_state, source, getAcknowledge(),
					     _state->settings->key(subscription.topic.name), subscription.name, "$",
					     false);
    }

    void doUnsubscribe(const anch::msg::Subscription& subscription) override {
      _state->link.call({"XGROUP", "DESTROY", _state->settings->key(subscription.topic.name), subscription.name});
    }

    void doCommit() override {
      std::vector<Command> commands = std::move(_state->pending);
      _state->pending.clear();
      _state->acknowledged.clear();
      if(!commands.empty()) {
	_state->execute(commands);
      }
    }

    void doRollback() override {
      _state->pending.clear();
      std::vector<std::pair<RedisReceiver*, Entry>> acknowledged = std::move(_state->acknowledged);
      _state->acknowledged.clear();
      for(auto& [receiver, entry] : acknowledged) {
	if(_state->receivers.contains(receiver)) {
	  receiver->redeliver(std::move(entry));
	}
      }
    }

    void doClose() override {
      if(!_state->transacted) {
	return;
      }
      try {
	doRollback();
      } catch(const MsgException& error) {
	logger().warn("Redis transaction not rolled back cleanly: ", error.what());
      }
    }
  };

  /*!
   * Redis connection: settings and commands of the server, shared by sessions which have their own connections
   */
  class RedisConnection: public anch::msg::Connection {
  private:
    /*! Settings */
    std::shared_ptr<const Settings> _settings;
    /*! Commands of the server */
    Features _features;

  public:
    /*!
     * \ref RedisConnection constructor: checks the server access and detects its commands
     *
     * \param settings the settings
     */
    explicit RedisConnection(Settings settings):
      anch::msg::Connection(anch::msg::redis::capabilities()),
      _settings(std::make_shared<const Settings>(std::move(settings))), _features() {
      Link link(_settings);
      link.call({"PING"});
      if(!_settings->compatible) {
	Reply reply = link.call({"COMMAND", "INFO", "XACKDEL", "XNACK"});
	if(reply->type == REDIS_REPLY_ARRAY && reply->elements == 2) {
	  _features.ackDelete = (reply->element[0]->type == REDIS_REPLY_ARRAY);
	  _features.nack = (reply->element[1]->type == REDIS_REPLY_ARRAY);
	}
      }
      logger().debug("Redis server ", _settings->host, ':', _settings->port, ": XACKDEL ",
		     _features.ackDelete ? "used" : "not used", ", XNACK ", _features.nack ? "used" : "not used");
    }

    /*!
     * \ref RedisConnection destructor
     */
    ~RedisConnection() noexcept override {
      close();
    }

  protected:
    std::unique_ptr<anch::msg::Session> makeSession(anch::msg::Acknowledge acknowledge, bool transacted) override {
      return std::make_unique<RedisSession>(_settings, _features, acknowledge, transacted);
    }

    bool checkConnection() const noexcept override {
      return true;
    }

    void doClose() override {
      // Nothing to do: sessions have their own connections
    }
  };

}

std::shared_ptr<anch::msg::Connection>
anch::msg::redis::connect(const ConnectionConfiguration& configuration) {
  return std::make_shared<anch::msg::redis::detail::RedisConnection>(
    anch::msg::redis::detail::Settings::of(configuration));
}

anch::msg::Capabilities
anch::msg::redis::capabilities() {
  return anch::msg::Capabilities{
    Capability::QUEUES,
    Capability::TOPICS,
    Capability::DURABLE_SUBSCRIPTIONS,
    Capability::SHARED_SUBSCRIPTIONS,
    Capability::ACKNOWLEDGE,
    Capability::REQUEUE,
    Capability::DEAD_LETTER,
    Capability::DELIVERY_COUNT,
    Capability::EXPIRATION,
    Capability::PROPERTIES,
    Capability::TRANSACTIONS
  };
}

anch::msg::Connection*
anch_msg_create_connection(const ConnectionConfiguration& configuration) {
  return new anch::msg::redis::detail::RedisConnection(anch::msg::redis::detail::Settings::of(configuration));
}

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

#include "msg/redis/detail.hpp"

using anch::msg::Capability;
using anch::msg::ConnectionConfiguration;

namespace anch::msg::redis::detail {

  using anch::msg::driver::RESERVED_PREFIX;
  using anch::msg::driver::millis;

  /*! Field: message body */
  constexpr std::string_view BODY_FIELD = "body";

  /*! Field: content type */
  constexpr std::string_view CONTENT_TYPE_FIELD = anch::msg::driver::CONTENT_TYPE_HEADER;

  /*! Field: message identifier */
  constexpr std::string_view ID_FIELD = anch::msg::driver::ID_HEADER;

  /*! Field: sending instant in nanoseconds */
  constexpr std::string_view TIMESTAMP_FIELD = anch::msg::driver::TIMESTAMP_HEADER;

  /*! Field: correlation identifier */
  constexpr std::string_view CORRELATION_FIELD = anch::msg::driver::CORRELATION_HEADER;

  /*! Field: reply destination description (\c queue:name or \c topic:name ) */
  constexpr std::string_view REPLY_TO_FIELD = anch::msg::driver::REPLY_TO_HEADER;

  /*! Field: ordering key */
  constexpr std::string_view GROUP_KEY_FIELD = anch::msg::driver::GROUP_KEY_HEADER;

  /*! Field: expiration instant in milliseconds since epoch */
  constexpr std::string_view EXPIRATION_FIELD = anch::msg::driver::EXPIRATION_HEADER;

  /*! Consumer group of queues */
  constexpr std::string_view QUEUE_GROUP = "anch.queue";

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
   * Raise a messaging exception (Redis client errors)
   *
   * \param message the error message
   * \param fatal \c true when the connection is not usable anymore
   */
  [[noreturn]] void
  raise(const std::string& message, bool fatal) {
    throw MsgException(message, fatal);
  }

  Settings
  Settings::of(const ConnectionConfiguration& configuration) {
    Settings settings;
    settings.name = configuration.name;
    settings.endpoint = std::make_shared<const anch::redis::Endpoint>(
      anch::redis::endpointOf("Messaging configuration " + configuration.name, configuration.parameters, logger(),
			      raise));
    settings.keyPrefix = configuration.parameter("key-prefix").value_or("");
    settings.deadLetterStream = configuration.parameter("dead-letter-stream").value_or("anch.msg.dead-letter");
    settings.claimIdle = std::chrono::milliseconds(configuration.integer("claim-idle", 30000, 1, INT32_MAX));
    if(configuration.parameter("max-length")) {
      settings.maxLength = configuration.integer("max-length", 0, 1, INT64_MAX);
    }
    settings.prefetch = configuration.integer("prefetch", 10, 1, 65535);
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
    return settings;
  }

  std::string
  Settings::key(std::string_view name) const {
    return keyPrefix + std::string(name);
  }

  uint32_t
  count(long long value) {
    if(value < 1) {
      return 1;
    }
    return value >= UINT32_MAX ? UINT32_MAX - 1 : static_cast<uint32_t>(value);
  }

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
    fields.emplace_back(TIMESTAMP_FIELD, std::to_string(anch::msg::driver::nanos(time)));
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

  SessionState::SessionState(std::shared_ptr<const Settings> config, Features serverFeatures, bool isTransacted):
    settings(config), features(serverFeatures), link(config->endpoint, COMMAND_TIMEOUT, raise),
    transacted(isTransacted), pending(), acknowledged(), receivers() {
    // Nothing to do
  }

  void
  SessionState::execute(const std::vector<Command>& commands) {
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
      anch::redis::Link link(_settings->endpoint, COMMAND_TIMEOUT, raise);
      link.call({"PING"});
      if(!_settings->compatible) {
	Reply reply = link.call({"COMMAND", "INFO", "XACKDEL", "XNACK"});
	if(reply->type == REDIS_REPLY_ARRAY && reply->elements == 2) {
	  _features.ackDelete = (reply->element[0]->type == REDIS_REPLY_ARRAY);
	  _features.nack = (reply->element[1]->type == REDIS_REPLY_ARRAY);
	}
      }
      logger().debug("Redis server ", _settings->endpoint->name(), ": XACKDEL ",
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

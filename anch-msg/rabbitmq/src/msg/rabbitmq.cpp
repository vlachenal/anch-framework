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

#include "msg/rabbitmq/detail.hpp"

using anch::msg::Capability;
using anch::msg::ConnectionConfiguration;

namespace anch::msg::rabbitmq::detail {

  amqp_bytes_t
  bytes(std::string_view value) {
    amqp_bytes_t res;
    res.len = value.size();
    res.bytes = const_cast<char*>(value.data());
    return res;
  }

  std::string
  str(amqp_bytes_t value) {
    if(value.bytes == NULL) {
      return std::string();
    }
    return std::string(static_cast<const char*>(value.bytes), value.len);
  }

  Settings
  Settings::of(const ConnectionConfiguration& configuration) {
    Settings settings;
    std::string url(configuration.parameter("url").value_or("amqp://guest:guest@localhost:5672/"));
    std::vector<char> buffer(url.begin(), url.end());
    buffer.push_back('\0');
    amqp_connection_info info;
    if(amqp_parse_url(buffer.data(), &info) != AMQP_STATUS_OK) {
      throw MsgException("Messaging configuration " + configuration.name + ": invalid URL " + url);
    }
    settings.host = info.host;
    settings.port = info.port;
    settings.user = info.user;
    settings.password = info.password;
    settings.vhost = (info.vhost == NULL || *info.vhost == '\0') ? "/" : info.vhost;
    settings.prefetch = static_cast<uint16_t>(configuration.integer("prefetch", 10, 0, 65535));
    settings.heartbeat = static_cast<int>(configuration.integer("heartbeat", 0, 0, 65535));
    settings.persistent = configuration.boolean("persistent", true);
    settings.deadLetterQueue = configuration.parameter("dead-letter-queue").value_or("anch.msg.dead-letter");
    if(configuration.parameter("queue-expires")) {
      settings.queueExpires = configuration.integer("queue-expires", 0, 0, INT32_MAX);
    }
    settings.tls = (info.ssl != 0);
    if(!settings.tls) {
      if(std::optional<std::string> key = anch::network::tlsParameter(configuration.parameters)) {
	throw MsgException("Messaging configuration " + configuration.name + ": " + *key + " needs an amqps URL");
      }
    }
    try {
      settings.tlsOptions = anch::network::tlsOptions(configuration.parameters);
    } catch(const std::invalid_argument& invalid) {
      throw MsgException("Messaging configuration " + configuration.name + ": " + invalid.what());
    }
    if(settings.tls && !settings.tlsOptions.verify) {
      anch::log::LoggerFactory::getLogger("anch::msg::rabbitmq")
	.warn("Messaging configuration ", configuration.name, ": broker certificate is not checked (tls-verify=false)");
    }
    return settings;
  }

  /*!
   * Delivery token
   */
  struct Token {
    /*! Delivery tag */
    uint64_t tag;
    /*! Delivery count */
    uint32_t deliveryCount;
    /*! Priority */
    uint8_t priority;
  };

  /*!
   * RabbitMQ receiver
   */
  class RabbitMQReceiver: public anch::msg::Receiver {
  private:
    /*! Session channel */
    std::shared_ptr<Channel> _channel;
    /*! Consumed queue */
    std::string _queue;
    /*! Consumer tag */
    std::string _tag;
    /*! Delivery tags which are not settled */
    std::set<uint64_t> _pending;

  public:
    /*!
     * \ref RabbitMQReceiver constructor
     *
     * \param channel the session channel
     * \param queue the consumed queue
     * \param exclusive \c true for the only consumer of the queue
     * \param source the source
     * \param acknowledge the acknowledgement mode
     */
    RabbitMQReceiver(std::shared_ptr<Channel> channel, std::string queue, bool exclusive,
		     const anch::msg::Source& source, anch::msg::Acknowledge acknowledge):
      anch::msg::Receiver(source, acknowledge, anch::msg::rabbitmq::capabilities()),
      _channel(std::move(channel)),
      _queue(std::move(queue)),
      _tag(),
      _pending() {
      _tag = _channel->consume(_queue, exclusive);
    }

    /*!
     * \ref RabbitMQReceiver destructor
     */
    ~RabbitMQReceiver() noexcept override {
      try {
	close();
      } catch(...) {
	// Connection lost: the broker delivers the messages again
      }
    }

  protected:
    std::optional<anch::msg::Delivery> doReceive(std::chrono::milliseconds timeout) override {
      std::optional<Received> received = _channel->receive(_tag, timeout);
      if(!received) {
	return std::nullopt;
      }
      _pending.insert(received->tag);
      return makeDelivery(std::move(received->message), received->deliveryCount,
			  Token{received->tag, received->deliveryCount, received->priority});
    }

    void doAcknowledge(const anch::msg::Delivery& delivery) override {
      const Token& token = std::any_cast<const Token&>(tokenOf(delivery));
      _channel->acknowledge(token.tag);
      _pending.erase(token.tag);
    }

    void doReject(const anch::msg::Delivery& delivery, bool requeue) override {
      const Token& token = std::any_cast<const Token&>(tokenOf(delivery));
      if(requeue) {
	// Published again with its delivery count, then acknowledged (classic queues do not count deliveries)
	_channel->publish("", _queue, delivery.message(), token.priority, std::nullopt, token.deliveryCount);
	_channel->acknowledge(token.tag);
      } else {
	_channel->reject(token.tag, false);
      }
      _pending.erase(token.tag);
    }

    void doClose() override {
      if(!_channel->isOpen()) {
	_pending.clear();
	return;
      }
      _channel->cancel(_tag);
      for(uint64_t tag : _pending) {
	_channel->reject(tag, true);
      }
      _pending.clear();
    }
  };

  /*!
   * RabbitMQ session
   */
  class RabbitMQSession: public anch::msg::Session {
  private:
    /*! Session channel */
    std::shared_ptr<Channel> _channel;

  public:
    /*!
     * \ref RabbitMQSession constructor
     *
     * \param settings the settings
     * \param acknowledge the acknowledgement mode
     * \param transacted \c true for a transacted session
     */
    RabbitMQSession(const Settings& settings, anch::msg::Acknowledge acknowledge, bool transacted):
      anch::msg::Session(acknowledge, transacted, anch::msg::rabbitmq::capabilities()),
      _channel(std::make_shared<Channel>(settings, transacted)) {
      // Nothing to do
    }

    /*!
     * \ref RabbitMQSession destructor
     */
    ~RabbitMQSession() noexcept override {
      close();
    }

  protected:
    void doSend(const anch::msg::Destination& destination, const anch::msg::Message& message,
		const anch::msg::SendOptions& options) override {
      _channel->checkOpen();
      const uint8_t priority = options.priority.value_or(4);
      if(const anch::msg::Queue* queue = std::get_if<anch::msg::Queue>(&destination)) {
	_channel->declareQueue(queue->name);
	_channel->publish("", queue->name, message, priority, options.timeToLive, 0);
      } else {
	const std::string& topic = std::get<anch::msg::Topic>(destination).name;
	_channel->declareExchange(topic);
	_channel->publish(topic, "", message, priority, options.timeToLive, 0);
      }
    }

    std::unique_ptr<anch::msg::Receiver> makeReceiver(const anch::msg::Source& source) override {
      _channel->checkOpen();
      if(const anch::msg::Queue* queue = std::get_if<anch::msg::Queue>(&source)) {
	_channel->declareQueue(queue->name);
	return std::make_unique<RabbitMQReceiver>(_channel, queue->name, false, source, getAcknowledge());
      }
      const anch::msg::Subscription& subscription = std::get<anch::msg::Subscription>(source);
      std::string queue = _channel->declareSubscription(subscription);
      const bool exclusive = !subscription.name.empty() && !subscription.shared;
      return std::make_unique<RabbitMQReceiver>(_channel, std::move(queue), exclusive, source, getAcknowledge());
    }

    void doUnsubscribe(const anch::msg::Subscription& subscription) override {
      _channel->checkOpen();
      _channel->deleteSubscription(subscription);
    }

    void doCommit() override {
      _channel->commit();
    }

    void doRollback() override {
      _channel->rollback();
    }

    void doClose() override {
      _channel->close();
    }
  };

  /*!
   * RabbitMQ connection: settings shared by sessions, which have their own AMQP connections
   */
  class RabbitMQConnection: public anch::msg::Connection {
  private:
    /*! Settings */
    Settings _settings;

  public:
    /*!
     * \ref RabbitMQConnection constructor: checks the broker access
     *
     * \param configuration the configuration
     */
    explicit RabbitMQConnection(const ConnectionConfiguration& configuration):
      anch::msg::Connection(anch::msg::rabbitmq::capabilities()),
      _settings(Settings::of(configuration)) {
      Channel check(_settings, false);
    }

    /*!
     * \ref RabbitMQConnection destructor
     */
    ~RabbitMQConnection() noexcept override {
      close();
    }

  protected:
    std::unique_ptr<anch::msg::Session> makeSession(anch::msg::Acknowledge acknowledge, bool transacted) override {
      return std::make_unique<RabbitMQSession>(_settings, acknowledge, transacted);
    }

    bool checkConnection() const noexcept override {
      return true;
    }

    void doClose() override {
      // Nothing to do: sessions have their own AMQP connections
    }
  };

}

std::shared_ptr<anch::msg::Connection>
anch::msg::rabbitmq::connect(const ConnectionConfiguration& configuration) {
  return std::make_shared<anch::msg::rabbitmq::detail::RabbitMQConnection>(configuration);
}

anch::msg::Capabilities
anch::msg::rabbitmq::capabilities() {
  return anch::msg::Capabilities{
    Capability::QUEUES,
    Capability::TOPICS,
    Capability::DURABLE_SUBSCRIPTIONS,
    Capability::SHARED_SUBSCRIPTIONS,
    Capability::ACKNOWLEDGE,
    Capability::REQUEUE,
    Capability::DEAD_LETTER,
    Capability::DELIVERY_COUNT,
    Capability::PRIORITY,
    Capability::EXPIRATION,
    Capability::PROPERTIES,
    Capability::TRANSACTIONS
  };
}

anch::msg::Connection*
anch_msg_create_connection(const ConnectionConfiguration& configuration) {
  return new anch::msg::rabbitmq::detail::RabbitMQConnection(configuration);
}

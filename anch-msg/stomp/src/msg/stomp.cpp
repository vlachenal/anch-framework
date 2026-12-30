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

#include "msg/stomp/detail.hpp"

using anch::msg::Capability;
using anch::msg::ConnectionConfiguration;
using anch::msg::MsgException;
using anch::msg::stomp::Broker;

namespace anch::msg::stomp::detail {

  using anch::msg::driver::RESERVED_PREFIX;

  /*!
   * Headers of STOMP and of brokers which are not message properties
   */
  const std::set<std::string, std::less<>> RESERVED_HEADERS = {
    "destination", "subscription", "ack", "id", "message-id", "content-length", "content-type", "content-encoding",
    "receipt", "receipt-id", "transaction", "persistent", "priority", "expires", "expiration", "timestamp",
    "redelivered", "correlation-id", "reply-to", "amqp-message-id", "destination-type", "subscription-type",
    "original-destination", "originalExpiration", "durable", "auto-delete", "exclusive", "x-queue-name",
    "x-max-priority", "x-expires", "x-message-ttl", "x-queue-type", "x-delivery-count", "type", "user-id", "app-id",
    "activemq.subscriptionName", "durable-subscription-name", "client-id", "prefetch-count", "activemq.prefetchSize"
  };

  /*!
   * Prefixes of headers of brokers which are not message properties
   */
  constexpr std::array<std::string_view, 7> RESERVED_PREFIXES = {
    RESERVED_PREFIX, "x-dead-letter-", "x-death", "x-first-death-", "x-last-death-", "_AMQ_", "JMSX"
  };

  bool
  reserved(std::string_view name) {
    if(RESERVED_HEADERS.contains(name)) {
      return true;
    }
    return std::ranges::any_of(RESERVED_PREFIXES, [name](std::string_view prefix) { return name.starts_with(prefix); });
  }

  std::string
  urlDecode(std::string_view value) {
    std::optional<std::string> res = anch::percentDecode(value);
    if(!res) {
      throw std::invalid_argument("invalid percent encoding");
    }
    return *res;
  }

  Frame
  sendFrame(const Settings& settings, const Target& target, const anch::msg::Message& message,
	    const anch::msg::SendOptions& options) {
    Frame frame{"SEND", target.headers, message.getBody()};
    frame.add("destination", target.destination);
    frame.add("content-type", message.getContentType().toString());
    if(settings.persistent) {
      frame.add("persistent", "true");
    }
    if(options.priority) {
      frame.add("priority", std::to_string(*options.priority));
    } else if(settings.broker == Broker::RABBITMQ || settings.broker == Broker::ARTEMIS) {
      frame.add("priority", "4");  // A message without priority has the lowest one in RabbitMQ priority queues
    }
    if(options.timeToLive) {
      if(settings.broker == Broker::RABBITMQ) {
	frame.add("expiration", std::to_string(options.timeToLive->count()));
      } else {
	const auto expires = std::chrono::duration_cast<std::chrono::milliseconds>(
	  std::chrono::system_clock::now().time_since_epoch()) + *options.timeToLive;
	frame.add("expires", std::to_string(expires.count()));
      }
    }
    frame.add("amqp-message-id", std::string(message.getId()));
    const auto time = static_cast<std::chrono::system_clock::time_point>(message.getTimestamp());
    frame.add(TIMESTAMP_HEADER, std::to_string(anch::msg::driver::nanos(time)));
    if(message.getCorrelationId()) {
      frame.add("correlation-id", *message.getCorrelationId());
    }
    if(message.getReplyTo()) {
      // STOMP destination for other clients (brokers check it), AnCH description for AnCH clients
      const anch::msg::Destination& replyTo = *message.getReplyTo();
      if(const anch::msg::Queue* queue = std::get_if<anch::msg::Queue>(&replyTo)) {
	frame.add("reply-to", settings.broker == Broker::ARTEMIS ? queue->name : "/queue/" + queue->name);
      } else {
	const std::string& topic = std::get<anch::msg::Topic>(replyTo).name;
	frame.add("reply-to", settings.broker == Broker::ARTEMIS ? topic : "/topic/" + topic);
      }
      frame.add(REPLY_TO_HEADER, anch::msg::toString(replyTo));
    }
    if(message.getGroupKey()) {
      frame.add(GROUP_KEY_HEADER, *message.getGroupKey());
    }
    for(const auto& [name, value] : message.getProperties()) {
      if(reserved(name)) {
	throw MsgException("Message property name '" + name + "' is reserved by STOMP or by brokers");
      }
      frame.add(name, value);
    }
    return frame;
  }

  /*!
   * STOMP session
   */
  class StompSession: public anch::msg::Session {
  private:
    /*! Settings */
    std::shared_ptr<const Settings> _settings;
    /*! Session connection */
    std::shared_ptr<Link> _link;
    /*! Current transaction (transacted sessions), shared with receivers */
    std::shared_ptr<std::string> _transaction;
    /*! Number of transactions */
    uint64_t _transactions;

  public:
    /*!
     * \ref StompSession constructor
     *
     * \param settings the settings
     * \param acknowledge the acknowledgement mode
     * \param transacted \c true for a transacted session
     */
    StompSession(std::shared_ptr<const Settings> settings, anch::msg::Acknowledge acknowledge, bool transacted):
      anch::msg::Session(acknowledge, transacted, anch::msg::stomp::capabilities(settings->broker)),
      _settings(settings),
      _link(std::make_shared<Link>(settings, std::nullopt)),
      _transaction(std::make_shared<std::string>()),
      _transactions(0) {
      if(transacted) {
	begin();
      }
    }

    /*!
     * \ref StompSession destructor
     */
    ~StompSession() noexcept override {
      close();
    }

  protected:
    void doSend(const anch::msg::Destination& destination, const anch::msg::Message& message,
		const anch::msg::SendOptions& options) override {
      _link->checkOpen();
      Target target;
      if(const anch::msg::Queue* q = std::get_if<anch::msg::Queue>(&destination)) {
	_link->declareDeadLetterQueue();
	target = _link->queue(q->name, false);
      } else {
	target = _link->topic(std::get<anch::msg::Topic>(destination).name, false);
      }
      Frame frame = sendFrame(*_settings, target, message, options);
      if(!_transaction->empty()) {
	frame.add("transaction", *_transaction);
      }
      // Sendings of a transaction are confirmed by the receipt of COMMIT (RabbitMQ sends their receipts then)
      if(_settings->receipts && _transaction->empty()) {
	_link->request(frame);
      } else {
	_link->write(frame);
      }
    }

    std::unique_ptr<anch::msg::Receiver> makeReceiver(const anch::msg::Source& source) override {
      _link->checkOpen();
      const anch::msg::Subscription* subscription = std::get_if<anch::msg::Subscription>(&source);
      std::shared_ptr<Link> link = _link;
      if(subscription != nullptr && !subscription->name.empty() && !rabbitmq()) {
	// ActiveMQ and Artemis durable subscriptions: own connection with the subscription client identifier
	link = std::make_shared<Link>(_settings, clientId(*subscription));
      } else if(rabbitmq() && !isTransacted()) {
	// RabbitMQ keeps the messages delivered to a closed subscription until its connection is closed
	link = std::make_shared<Link>(_settings, std::nullopt);
      }
      const bool own = (link != _link);
      Target target;
      if(const anch::msg::Queue* queue = std::get_if<anch::msg::Queue>(&source)) {
	link->declareDeadLetterQueue();
	target = link->queue(queue->name, true);
      } else {
	link->declareDeadLetterQueue();
	target = link->topic(subscription->topic.name, true);
      }
      Frame subscribe{"SUBSCRIBE", target.headers, {}};
      subscribe.add("destination", target.destination);
      if(subscription != nullptr) {
	for(const auto& [name, value] : durableHeaders(*subscription)) {
	  subscribe.add(name, value);
	}
      }
      auto receiver = std::make_unique<StompReceiver>(_settings, link, own, own ? nullptr : _transaction,
						      std::move(subscribe), source, getAcknowledge());
      return receiver;
    }

    void doUnsubscribe(const anch::msg::Subscription& subscription) override {
      _link->checkOpen();
      if(_settings->broker == Broker::RABBITMQ) {
	// The plugin deletes a durable subscription queue on UNSUBSCRIBE with the subscription headers
	_link->declareDeadLetterQueue();
	Target target = _link->topic(subscription.topic.name, true);
	const std::string id = _link->nextSubscription();
	Frame subscribe{"SUBSCRIBE", target.headers, {}};
	subscribe.add("destination", target.destination).add("id", id).add("ack", "client-individual")
	  .add("prefetch-count", "1");
	std::vector<std::pair<std::string, std::string>> durable = durableHeaders(subscription);
	for(const auto& [name, value] : durable) {
	  subscribe.add(name, value);
	}
	_link->listen(id);
	_link->request(subscribe);
	Frame unsubscribe{"UNSUBSCRIBE", {}, {}};
	unsubscribe.add("id", id);
	for(const auto& [name, value] : durable) {
	  if(name == "durable" || name == "auto-delete" || name == "x-queue-name") {
	    unsubscribe.add(name, value);
	  }
	}
	_link->request(unsubscribe);
	_link->forget(id);
	return;
      }
      // ActiveMQ and Artemis: connection with the subscription client identifier
      Link link(_settings, clientId(subscription));
      Frame unsubscribe{"UNSUBSCRIBE", {}, {}};
      unsubscribe.add("id", "unsubscribe");
      for(const auto& [name, value] : durableHeaders(subscription)) {
	unsubscribe.add(name, value);
      }
      link.request(unsubscribe);
    }

    void doCommit() override {
      end("COMMIT");
      begin();
    }

    void doRollback() override {
      end("ABORT");
      begin();
    }

    void doClose() override {
      if(!_transaction->empty() && _link->isOpen()) {
	try {
	  end("ABORT");
	} catch(...) {
	  // Connection is closed anyway
	}
      }
      _link->close();
    }

  private:
    /*!
     * RabbitMQ status
     *
     * \return \c true for RabbitMQ
     */
    bool rabbitmq() const noexcept {
      return _settings->broker == Broker::RABBITMQ;
    }

    /*!
     * Client identifier of a durable subscription (ActiveMQ, Artemis)
     *
     * \param subscription the subscription
     *
     * \return the client identifier
     */
    std::string clientId(const anch::msg::Subscription& subscription) const {
      return _settings->clientId + '.' + subscription.topic.name + '.' + subscription.name;
    }

    /*!
     * Headers of a named subscription
     *
     * \param subscription the subscription
     *
     * \return the headers
     */
    std::vector<std::pair<std::string, std::string>> durableHeaders(const anch::msg::Subscription& subscription) const {
      std::vector<std::pair<std::string, std::string>> headers;
      switch(_settings->broker) {
      case Broker::RABBITMQ:
	headers = _link->queueArguments("");
	if(!subscription.name.empty()) {
	  headers.emplace_back("durable", "true");
	  headers.emplace_back("auto-delete", "false");
	  headers.emplace_back("x-queue-name", subscription.topic.name + '.' + subscription.name);
	}
	break;
      case Broker::ACTIVEMQ:
	if(!subscription.name.empty()) {
	  headers.emplace_back("activemq.subscriptionName", subscription.name);
	}
	break;
      case Broker::ARTEMIS:
	if(!subscription.name.empty()) {
	  headers.emplace_back("durable-subscription-name", subscription.name);
	}
	break;
      default:
	break;
      }
      return headers;
    }

    /*!
     * Begin a transaction
     */
    void begin() {
      *_transaction = "tx-" + std::to_string(++_transactions);
      Frame frame{"BEGIN", {}, {}};
      frame.add("transaction", *_transaction);
      _link->write(frame);
    }

    /*!
     * End the current transaction
     *
     * \param command \c COMMIT or \c ABORT
     */
    void end(const std::string& command) {
      Frame frame{command, {}, {}};
      frame.add("transaction", *_transaction);
      _transaction->clear();
      _link->request(frame);
    }
  };

  /*!
   * STOMP connection: settings shared by sessions, which have their own STOMP connections
   */
  class StompConnection: public anch::msg::Connection {
  private:
    /*! Settings, shared with sessions */
    std::shared_ptr<const Settings> _settings;

  public:
    /*!
     * \ref StompConnection constructor: checks the broker access
     *
     * \param settings the settings
     */
    explicit StompConnection(Settings settings):
      anch::msg::Connection(anch::msg::stomp::capabilities(settings.broker)),
      _settings(std::make_shared<const Settings>(std::move(settings))) {
      Link check(_settings, std::nullopt);
    }

    /*!
     * \ref StompConnection destructor
     */
    ~StompConnection() noexcept override {
      close();
    }

  protected:
    std::unique_ptr<anch::msg::Session> makeSession(anch::msg::Acknowledge acknowledge, bool transacted) override {
      return std::make_unique<StompSession>(_settings, acknowledge, transacted);
    }

    bool checkConnection() const noexcept override {
      return true;
    }

    void doClose() override {
      // Nothing to do: sessions have their own STOMP connections
    }
  };

}

Broker
anch::msg::stomp::brokerOf(std::string_view name) {
  std::string lower(name);
  std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  if(lower == "rabbitmq") {
    return Broker::RABBITMQ;
  }
  if(lower == "activemq") {
    return Broker::ACTIVEMQ;
  }
  if(lower == "artemis") {
    return Broker::ARTEMIS;
  }
  if(lower == "generic") {
    return Broker::GENERIC;
  }
  throw MsgException("Unknown STOMP broker '" + std::string(name) + "' (rabbitmq, activemq, artemis or generic)");
}

std::shared_ptr<anch::msg::Connection>
anch::msg::stomp::connect(const ConnectionConfiguration& configuration) {
  return std::make_shared<anch::msg::stomp::detail::StompConnection>(
    anch::msg::stomp::detail::Settings::of(configuration));
}

anch::msg::Capabilities
anch::msg::stomp::capabilities(Broker broker) {
  anch::msg::Capabilities caps{
    Capability::QUEUES,
    Capability::TOPICS,
    Capability::ACKNOWLEDGE,
    Capability::REQUEUE,
    Capability::DEAD_LETTER,
    Capability::DELIVERY_COUNT,
    Capability::EXPIRATION,
    Capability::PROPERTIES,
    Capability::TRANSACTIONS
  };
  switch(broker) {
  case Broker::RABBITMQ:
  case Broker::ARTEMIS:
    caps.add(Capability::DURABLE_SUBSCRIPTIONS);
    caps.add(Capability::SHARED_SUBSCRIPTIONS);
    caps.add(Capability::PRIORITY);
    break;
  case Broker::ACTIVEMQ:
    caps.add(Capability::DURABLE_SUBSCRIPTIONS);
    break;
  case Broker::GENERIC:
    caps.remove(Capability::EXPIRATION);
    break;
  }
  return caps;
}

anch::msg::Connection*
anch_msg_create_connection(const ConnectionConfiguration& configuration) {
  return new anch::msg::stomp::detail::StompConnection(anch::msg::stomp::detail::Settings::of(configuration));
}

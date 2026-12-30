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

#include "msg/kafka/detail.hpp"

using anch::msg::Capability;
using anch::msg::ConnectionConfiguration;
using anch::msg::kafka::QueueMode;

namespace anch::msg::kafka::detail {

  using anch::msg::driver::RESERVED_PREFIX;

  const anch::log::Logger&
  logger() {
    return anch::log::LoggerFactory::getLogger("anch::msg::kafka");
  }

  bool
  reserved(std::string_view name) {
    return name == CONTENT_TYPE_HEADER || name.starts_with(RESERVED_PREFIX);
  }

  std::string
  urlDecode(std::string_view value) {
    std::optional<std::string> res = anch::percentDecode(value);
    if(!res) {
      throw std::invalid_argument("invalid percent encoding");
    }
    return *res;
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

  std::string
  describe(rd_kafka_resp_err_t error) {
    return std::string(rd_kafka_err2str(error));
  }

  /*!
   * Kafka session: sends with the connection producer, receivers have their own consumers
   */
  class KafkaSession: public anch::msg::Session {
  private:
    /*! Connection state */
    std::shared_ptr<Core> _core;

  public:
    /*!
     * \ref KafkaSession constructor
     *
     * \param core the connection state
     * \param acknowledge the acknowledgement mode
     */
    KafkaSession(std::shared_ptr<Core> core, anch::msg::Acknowledge acknowledge):
      anch::msg::Session(acknowledge, false, anch::msg::kafka::capabilities(core->settings.queues)),
      _core(std::move(core)) {
      // Nothing to do
    }

    /*!
     * \ref KafkaSession destructor
     */
    ~KafkaSession() noexcept override {
      close();
    }

  protected:
    void doSend(const anch::msg::Destination& destination, const anch::msg::Message& message,
		const anch::msg::SendOptions& options) override {
      // Copy: GCC 13 reports a reference returned by std::visit as possibly dangling
      const std::string topic = std::visit([](const auto& value) { return value.name; }, destination);
      _core->produce(topic, message.getGroupKey(), message.getBody(),
		     millis(static_cast<std::chrono::system_clock::time_point>(message.getTimestamp())),
		     encode(message, options));
    }

    std::unique_ptr<anch::msg::Receiver> makeReceiver(const anch::msg::Source& source) override {
      if(const anch::msg::Subscription* subscription = std::get_if<anch::msg::Subscription>(&source)) {
	if(!subscription->name.empty() && !subscription->shared) {
	  throw MsgException("Kafka cannot ensure that subscription " + subscription->name + " to topic "
			     + subscription->topic.name + " has a single receiver: durable subscriptions are shared");
	}
      }
#ifdef ANCH_MSG_KAFKA_SHARE
      if(_core->settings.queues == QueueMode::SHARE && std::holds_alternative<anch::msg::Queue>(source)) {
	return std::make_unique<ShareReceiver>(_core, std::get<anch::msg::Queue>(source), getAcknowledge());
      }
#endif
      return std::make_unique<GroupReceiver>(_core, source, getAcknowledge());
    }

    void doUnsubscribe(const anch::msg::Subscription& subscription) override {
      _core->deleteGroup(_core->group(subscription.topic.name + '.' + subscription.name), true);
    }

    void doCommit() override {
      throw MsgException("Kafka sessions are not transacted");
    }

    void doRollback() override {
      throw MsgException("Kafka sessions are not transacted");
    }

    void doClose() override {
      // Nothing to do: receivers have their own consumers
    }
  };

  /*!
   * Kafka connection: shared producer
   */
  class KafkaConnection: public anch::msg::Connection {
  private:
    /*! Connection state, shared with sessions and receivers */
    std::shared_ptr<Core> _core;

  public:
    /*!
     * \ref KafkaConnection constructor: checks the brokers access
     *
     * \param settings the settings
     */
    explicit KafkaConnection(Settings settings):
      anch::msg::Connection(anch::msg::kafka::capabilities(settings.queues)),
      _core(std::make_shared<Core>(std::move(settings))) {
      // Nothing to do
    }

    /*!
     * \ref KafkaConnection destructor
     */
    ~KafkaConnection() noexcept override {
      close();
    }

  protected:
    std::unique_ptr<anch::msg::Session> makeSession(anch::msg::Acknowledge acknowledge, bool) override {
      return std::make_unique<KafkaSession>(_core, acknowledge);
    }

    bool checkConnection() const noexcept override {
      return rd_kafka_fatal_error(_core->producer, NULL, 0) == RD_KAFKA_RESP_ERR_NO_ERROR;
    }

    void doClose() override {
      rd_kafka_flush(_core->producer, COMMIT_TIMEOUT_MS);
    }
  };

}

bool
anch::msg::kafka::shareGroupsAvailable() noexcept {
#ifdef ANCH_MSG_KAFKA_SHARE
  return true;
#else
  return false;
#endif
}

std::shared_ptr<anch::msg::Connection>
anch::msg::kafka::connect(const ConnectionConfiguration& configuration) {
  return std::make_shared<anch::msg::kafka::detail::KafkaConnection>(
    anch::msg::kafka::detail::Settings::of(configuration));
}

anch::msg::Capabilities
anch::msg::kafka::capabilities(QueueMode mode) {
  anch::msg::Capabilities caps{
    Capability::QUEUES,
    Capability::TOPICS,
    Capability::DURABLE_SUBSCRIPTIONS,
    Capability::SHARED_SUBSCRIPTIONS,
    Capability::ACKNOWLEDGE,
    Capability::REQUEUE,
    Capability::DEAD_LETTER,
    Capability::EXPIRATION,
    Capability::PROPERTIES
  };
  if(mode == QueueMode::SHARE) {
    caps.add(Capability::DELIVERY_COUNT);
  }
  return caps;
}

anch::msg::Connection*
anch_msg_create_connection(const ConnectionConfiguration& configuration) {
  return new anch::msg::kafka::detail::KafkaConnection(anch::msg::kafka::detail::Settings::of(configuration));
}

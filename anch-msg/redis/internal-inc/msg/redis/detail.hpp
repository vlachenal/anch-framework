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

#pragma once

#include "msg/redis.hpp"

#include "msg/driver.hpp"
#include "msg/msgException.hpp"
#include "msg/receiver.hpp"
#include "msg/session.hpp"

#include "log/loggerFactory.hpp"
#include "redis/client.hpp"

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

  /*! Field: stream of a dead letter message */
  constexpr std::string_view DEAD_LETTER_STREAM_FIELD = "x-anch-dead-letter-stream";

  /*! Field: entry identifier of a dead letter message */
  constexpr std::string_view DEAD_LETTER_ID_FIELD = "x-anch-dead-letter-id";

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
  logger();

  /*!
   * Integer value
   *
   * \param value the text
   *
   * \return the value, if it is an integer
   */
  std::optional<int64_t>
  integer(std::string_view value);

  /*!
   * Redis connection settings
   */
  struct Settings {
    /*! Configuration name */
    std::string name;
    /*! Server (URL and TLS parameters) */
    std::shared_ptr<const anch::redis::Endpoint> endpoint;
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

    /*!
     * Read settings
     *
     * \param configuration the connection configuration
     *
     * \return the settings
     */
    static Settings of(const ConnectionConfiguration& configuration);

    /*!
     * Stream key
     *
     * \param name the queue or topic name
     *
     * \return the key
     */
    std::string key(std::string_view name) const;
  };

  using anch::redis::Command;
  using anch::redis::Reply;
  using anch::redis::text;

  /*!
   * Commands of the server which are used when they are available
   */
  struct Features {
    /*! \c XACKDEL (Redis 8.2, Valkey 9.0) */
    bool ackDelete = false;
    /*! \c XNACK (Redis 8.8) and \c XREADGROUP \c CLAIM (Redis 8.4) */
    bool nack = false;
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
  count(long long value);

  /*!
   * Parse an entry of a stream reply
   *
   * \param reply the entry reply (identifier, fields [, idle time, previous deliveries])
   *
   * \return the entry, nothing when it has been deleted
   */
  std::optional<Entry>
  parse(const redisReply* reply);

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
  decode(const Entry& entry);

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
    anch::redis::Link link;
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
    SessionState(std::shared_ptr<const Settings> config, Features serverFeatures, bool isTransacted);

    /*!
     * Execute commands atomically (\c MULTI / \c EXEC )
     *
     * \param commands the commands
     */
    void execute(const std::vector<Command>& commands);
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
		  bool temporary);

    /*!
     * \ref RedisReceiver destructor
     */
    ~RedisReceiver() noexcept override;

    /*!
     * Deliver again a message (rejected, or acknowledged in a rolled back transaction)
     *
     * \param entry the entry
     */
    void redeliver(Entry entry);

  protected:
    std::optional<anch::msg::Delivery> doReceive(std::chrono::milliseconds timeout) override;

    void doAcknowledge(const anch::msg::Delivery& delivery) override;

    void doReject(const anch::msg::Delivery& delivery, bool requeue) override;

    void doClose() override;

  private:
    /*!
     * Acknowledgement command
     *
     * \param id the entry identifier
     *
     * \return the command
     */
    Command acknowledgement(const std::string& id) const;

    /*!
     * Read entries
     *
     * \param timeout the waiting time
     */
    void fetch(std::chrono::milliseconds timeout);

    /*!
     * Claim the messages which are not acknowledged by stopped consumers (compatible commands)
     */
    void reclaim();
  };

}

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

#include "msg/kafka.hpp"

#include "msg/driver.hpp"
#include "msg/msgException.hpp"
#include "msg/receiver.hpp"
#include "msg/session.hpp"

#include "log/loggerFactory.hpp"
#include "stringUtils.hpp"

#include <librdkafka/rdkafka.h>

#include <atomic>
#include <charconv>
#include <functional>
#include <chrono>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

using anch::msg::Capability;
using anch::msg::ConnectionConfiguration;
using anch::msg::MsgException;
using anch::msg::kafka::QueueMode;

namespace anch::msg::kafka::detail {

  using anch::msg::driver::CONTENT_TYPE_HEADER;
  using anch::msg::driver::CORRELATION_HEADER;
  using anch::msg::driver::EXPIRATION_HEADER;
  using anch::msg::driver::ID_HEADER;
  using anch::msg::driver::REPLY_TO_HEADER;
  using anch::msg::driver::TIMESTAMP_HEADER;
  using anch::msg::driver::millis;

  /*! Header: topic of a dead letter message */
  constexpr std::string_view DEAD_LETTER_TOPIC_HEADER = "x-anch-dead-letter-topic";

  /*! Header: partition of a dead letter message */
  constexpr std::string_view DEAD_LETTER_PARTITION_HEADER = "x-anch-dead-letter-partition";

  /*! Header: offset of a dead letter message */
  constexpr std::string_view DEAD_LETTER_OFFSET_HEADER = "x-anch-dead-letter-offset";

  /*! Waiting time of administration requests and metadata */
  constexpr int ADMIN_TIMEOUT_MS = 30000;

  /*! Waiting time of the brokers when the connection is created */
  constexpr int CONNECT_TIMEOUT_MS = 10000;

  /*! Waiting time of synchronous commits and seeks */
  constexpr int COMMIT_TIMEOUT_MS = 10000;

  /*!
   * Driver logger
   *
   * \return the logger
   */
  const anch::log::Logger&
  logger();

  /*!
   * \c true when a header is not a message property
   *
   * \param name the header name
   *
   * \return \c true for content type and AnCH headers
   */
  bool
  reserved(std::string_view name);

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
  urlDecode(std::string_view value);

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
   * Error description
   *
   * \param error the librdkafka error code
   *
   * \return the description
   */
  std::string
  describe(rd_kafka_resp_err_t error);

  /*!
   * Kafka connection settings
   */
  struct Settings {
    /*! Configuration name */
    std::string name;
    /*! Bootstrap servers */
    std::string servers;
    /*! How queues are read */
    QueueMode queues = QueueMode::CONSUMER_GROUP;
    /*! Consumer groups prefix */
    std::string groupPrefix;
    /*! Dead letter topic */
    std::string deadLetterTopic;
    /*! Create missing topics */
    bool createTopics = true;
    /*! Partitions of the created topics (-1: broker default) */
    int partitions = -1;
    /*! Replication factor of the created topics (-1: broker default) */
    int replication = -1;
    /*! librdkafka properties of the driver (servers, security) */
    std::vector<std::pair<std::string, std::string>> properties;
    /*! librdkafka properties of the configuration (\c kafka.\<property\> ), set last */
    std::vector<std::pair<std::string, std::string>> overrides;

    /*!
     * Read settings
     *
     * \param configuration the connection configuration
     *
     * \return the settings
     */
    static Settings of(const ConnectionConfiguration& configuration);
  };

  /*!
   * Set a librdkafka property
   *
   * \param settings the settings
   * \param conf the configuration
   * \param key the property key
   * \param value the property value
   */
  void
  set(const Settings& settings, rd_kafka_conf_t* conf, const std::string& key, const std::string& value);

  /*!
   * librdkafka configuration of a client
   *
   * \param settings the settings
   * \param specific the properties of the client, set before those of the configuration
   *
   * \return the configuration
   */
  rd_kafka_conf_t*
  makeConf(const Settings& settings, const std::vector<std::pair<std::string, std::string>>& specific);

  /*!
   * Record headers, owned until librdkafka takes them
   */
  using Headers = std::unique_ptr<rd_kafka_headers_t, decltype(&rd_kafka_headers_destroy)>;

  /*!
   * Partitions list
   */
  class PartitionList {
  public:
    /*! librdkafka list */
    rd_kafka_topic_partition_list_t* list;

    /*!
     * \ref PartitionList constructor
     *
     * \param size the initial size
     */
    explicit PartitionList(int size = 1);

    PartitionList(const PartitionList&) = delete;

    /*!
     * \ref PartitionList destructor
     */
    ~PartitionList() noexcept;

    /*!
     * Add a partition
     *
     * \param topic the topic
     * \param partition the partition
     * \param offset the offset
     */
    void add(const std::string& topic, int32_t partition, int64_t offset);
  };

  /*!
   * State shared by the sessions of a connection: settings, producer (thread safe), created topics
   */
  class Core {
  public:
    /*! Settings */
    const Settings settings;
    /*! Producer, also used for metadata and administration */
    rd_kafka_t* producer;

  private:
    /*! Topics known to exist */
    std::set<std::string, std::less<>> _topics;
    /*! Share groups whose reset policy is set (share groups only) */
    std::set<std::string, std::less<>> _shareGroups;
    /*! Mutex of topics and groups */
    std::mutex _mutex;

  public:
    /*!
     * \ref Core constructor: creates the producer and checks the brokers access
     *
     * \param settings the settings
     */
    explicit Core(Settings config);

    Core(const Core&) = delete;

    /*!
     * \ref Core destructor: waits for the messages being sent
     */
    ~Core() noexcept;

    /*!
     * Partitions of a topic, waiting for their leaders
     *
     * \param topic the topic
     *
     * \return the partitions, empty when the topic does not exist
     */
    std::vector<int32_t> partitions(const std::string& topic);

    /*!
     * \c true when a topic exists, without creating it (the metadata of one topic creates it when the broker
     * creates topics automatically)
     *
     * \param topic the topic
     *
     * \return \c true when it exists
     */
    bool exists(const std::string& topic);

    /*!
     * Create a topic when it does not exist (\c create-topics ), check that it exists otherwise
     *
     * \param topic the topic
     */
    void ensureTopic(const std::string& topic);

    /*!
     * End offsets of the partitions of a topic
     *
     * \param topic the topic
     *
     * \return the offsets by partition
     */
    std::map<int32_t, int64_t> ends(const std::string& topic);

    /*!
     * Send a record and wait for the broker acknowledgement
     *
     * \param topic the topic
     * \param key the record key
     * \param body the record value
     * \param timestamp the record timestamp (milliseconds)
     * \param headers the record headers
     */
    void produce(const std::string& topic, const std::optional<std::string>& key, const std::string& body,
		 int64_t timestamp, Headers headers);

    /*!
     * Delete a consumer group
     *
     * \param group the group
     * \param required \c true to report errors (but a missing group)
     */
    void deleteGroup(const std::string& group, bool required);

#ifdef ANCH_MSG_KAFKA_SHARE
    /*!
     * Set the share group reset policy to the beginning of partitions, once by connection: queues keep the messages
     * sent before their first receiver
     *
     * \param group the share group
     */
    void shareFromBeginning(const std::string& group);

#endif // ANCH_MSG_KAFKA_SHARE

    /*!
     * Consumer group name
     *
     * \param name the name without prefix
     *
     * \return the name
     */
    std::string group(std::string_view name) const;
  };

  /*!
   * Record headers of a message
   *
   * \param message the message
   * \param options the sending options
   *
   * \return the headers
   *
   * \throw anch::msg::MsgException when a property name is reserved
   */
  Headers
  encode(const anch::msg::Message& message, const anch::msg::SendOptions& options);

  /*!
   * Received record
   */
  struct Record {
    /*! Message */
    anch::msg::Message message;
    /*! \c true when the message has expired */
    bool expired = false;
  };

  /*!
   * Decode a record
   *
   * \param record the record
   *
   * \return the message
   */
  Record
  decode(const rd_kafka_message_t* record);

  /*!
   * Copy a message to the dead letter topic
   *
   * \param core the connection state
   * \param message the message
   * \param topic the topic of the message
   * \param partition the partition of the message
   * \param offset the offset of the message
   */
  void
  deadLetter(Core& core, const anch::msg::Message& message, const std::string& topic, int32_t partition,
	     int64_t offset);

  /*!
   * Delivery token of a consumer group receiver
   */
  struct GroupToken {
    /*! Partition */
    int32_t partition;
    /*! Offset */
    int64_t offset;
    /*! Delivery identifier (a message delivered again has a new one) */
    uint64_t id;
  };

  /*!
   * Consumer group receiver: positions committed by partition
   */
  class GroupReceiver: public anch::msg::Receiver {
  private:
    /*!
     * Delivered message
     */
    struct Delivered {
      /*! Delivery identifier */
      uint64_t id;
      /*! \c true when acknowledged */
      bool settled;
    };

    /*!
     * Partition state
     */
    struct Partition {
      /*! Delivered messages, by offset */
      std::map<int64_t, Delivered> delivered;
      /*! Deliveries of messages delivered again, by offset */
      std::map<int64_t, uint32_t> deliveries;
    };

    /*! Connection state */
    std::shared_ptr<Core> _core;
    /*! Topic */
    std::string _topic;
    /*! Consumer group */
    std::string _group;
    /*! \c true for a temporary subscription */
    bool _temporary;
    /*! Start offsets of partitions without committed offset (subscriptions) */
    std::map<int32_t, int64_t> _starts;
    /*! \c true when offsets are committed (queues and durable subscriptions) */
    bool _commit;
    /*! Consumer */
    rd_kafka_t* _consumer;
    /*! Assigned partitions */
    std::map<int32_t, Partition> _partitions;
    /*! Last delivery identifier */
    uint64_t _lastId;

  public:
    /*!
     * \ref GroupReceiver constructor
     *
     * \param core the connection state
     * \param source the source
     * \param acknowledge the acknowledgement mode
     */
    GroupReceiver(std::shared_ptr<Core> core, const anch::msg::Source& source, anch::msg::Acknowledge acknowledge);

    /*!
     * \ref GroupReceiver destructor
     */
    ~GroupReceiver() noexcept override;

  protected:
    std::optional<anch::msg::Delivery> doReceive(std::chrono::milliseconds timeout) override;

    void doAcknowledge(const anch::msg::Delivery& delivery) override;

    void doReject(const anch::msg::Delivery& delivery, bool requeue) override;

    void doClose() override;

  private:
    /*!
     * Raise an exception on fatal consumer error
     */
    void checkFatal();

    /*!
     * \c true when a delivery is still pending (not delivered again, partition still assigned)
     *
     * \param token the delivery token
     *
     * \return \c true when it is pending
     */
    bool current(const GroupToken& token) const;

    /*!
     * Acknowledge a message and store the position of the partition after its acknowledged messages
     *
     * \param partition the partition
     * \param offset the offset
     * \param id the delivery identifier
     */
    void settle(int32_t partition, int64_t offset, uint64_t id);

    /*!
     * Partitions assignment
     *
     * \param partitions the assigned partitions
     */
    void assign(rd_kafka_topic_partition_list_t* partitions);

    /*!
     * Partitions revocation
     *
     * \param partitions the revoked partitions
     */
    void revoke(rd_kafka_topic_partition_list_t* partitions);

    /*!
     * Apply an assignment change with the group rebalance protocol
     *
     * \param partitions the partitions
     * \param assigned \c true when they are assigned
     */
    void apply(rd_kafka_topic_partition_list_t* partitions, bool assigned);

    /*!
     * librdkafka rebalance callback
     *
     * \param error assignment or revocation
     * \param partitions the partitions
     * \param opaque the receiver
     */
    static void rebalance(rd_kafka_t*, rd_kafka_resp_err_t error, rd_kafka_topic_partition_list_t* partitions,
			  void* opaque);
  };

#ifdef ANCH_MSG_KAFKA_SHARE
  /*!
   * Delivery token of a share group receiver
   */
  struct ShareToken {
    /*! Partition */
    int32_t partition;
    /*! Offset */
    int64_t offset;
  };

  /*!
   * Share group receiver: messages acknowledged one by one
   */
  class ShareReceiver: public anch::msg::Receiver {
  private:
    /*! Connection state */
    std::shared_ptr<Core> _core;
    /*! Topic */
    std::string _topic;
    /*! Share consumer */
    rd_kafka_share_t* _consumer;
    /*! Last read messages */
    rd_kafka_messages_t* _batch;
    /*! Next message of the batch */
    std::size_t _next;
    /*! Delivered messages which are not acknowledged yet */
    std::set<std::pair<int32_t, int64_t>> _pending;

  public:
    /*!
     * \ref ShareReceiver constructor
     *
     * \param core the connection state
     * \param queue the queue
     * \param acknowledge the acknowledgement mode
     */
    ShareReceiver(std::shared_ptr<Core> core, const anch::msg::Queue& queue, anch::msg::Acknowledge acknowledge);

    /*!
     * \ref ShareReceiver destructor
     */
    ~ShareReceiver() noexcept override;

  protected:
    std::optional<anch::msg::Delivery> doReceive(std::chrono::milliseconds timeout) override;

    void doAcknowledge(const anch::msg::Delivery& delivery) override;

    void doReject(const anch::msg::Delivery& delivery, bool requeue) override;

    void doClose() override;

  private:
    /*!
     * Acknowledge a delivered message
     *
     * \param token the delivery token
     * \param type the acknowledgement type
     */
    void settle(const ShareToken& token, rd_kafka_share_AcknowledgeType_t type);

    /*!
     * Acknowledge a message
     *
     * \param partition the partition
     * \param offset the offset
     * \param type the acknowledgement type
     */
    void acknowledge(int32_t partition, int64_t offset, rd_kafka_share_AcknowledgeType_t type);
  };

#endif // ANCH_MSG_KAFKA_SHARE

}

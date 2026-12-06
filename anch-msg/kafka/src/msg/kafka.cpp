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
#include "msg/kafka.hpp"

#include "msg/msgException.hpp"
#include "msg/receiver.hpp"
#include "msg/session.hpp"

#include "log/loggerFactory.hpp"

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

  /*! Header: content type */
  constexpr std::string_view CONTENT_TYPE_HEADER = "content-type";

  /*! Header: message identifier */
  constexpr std::string_view ID_HEADER = "x-anch-id";

  /*! Header: sending instant in nanoseconds */
  constexpr std::string_view TIMESTAMP_HEADER = "x-anch-timestamp";

  /*! Header: correlation identifier */
  constexpr std::string_view CORRELATION_HEADER = "x-anch-correlation-id";

  /*! Header: reply destination description (\c queue:name or \c topic:name ) */
  constexpr std::string_view REPLY_TO_HEADER = "x-anch-reply-to";

  /*! Header: expiration instant in milliseconds since epoch */
  constexpr std::string_view EXPIRATION_HEADER = "x-anch-expiration";

  /*! Header: topic of a dead letter message */
  constexpr std::string_view DEAD_LETTER_TOPIC_HEADER = "x-anch-dead-letter-topic";

  /*! Header: partition of a dead letter message */
  constexpr std::string_view DEAD_LETTER_PARTITION_HEADER = "x-anch-dead-letter-partition";

  /*! Header: offset of a dead letter message */
  constexpr std::string_view DEAD_LETTER_OFFSET_HEADER = "x-anch-dead-letter-offset";

  /*! Prefix of the AnCH headers, which are not message properties */
  constexpr std::string_view RESERVED_PREFIX = "x-anch-";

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
  logger() {
    return anch::log::LoggerFactory::getLogger("anch::msg::kafka");
  }

  /*!
   * \c true when a header is not a message property
   *
   * \param name the header name
   *
   * \return \c true for content type and AnCH headers
   */
  bool
  reserved(std::string_view name) {
    return name == CONTENT_TYPE_HEADER || name.starts_with(RESERVED_PREFIX);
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
   * \param max the maximum value
   *
   * \return the value
   */
  int
  integer(const ConnectionConfiguration& configuration, std::string_view key, int defaultValue, int max) {
    std::optional<std::string_view> value = configuration.parameter(key);
    if(!value) {
      return defaultValue;
    }
    std::optional<int64_t> res = integer(*value);
    if(!res || *res < 1 || *res > max) {
      throw MsgException("Messaging configuration " + configuration.name + ": invalid " + std::string(key) + " '"
			 + std::string(*value) + "'");
    }
    return static_cast<int>(*res);
  }

  /*!
   * Boolean parameter
   *
   * \param configuration the configuration
   * \param key the parameter key
   * \param defaultValue the default value
   *
   * \return the value
   */
  bool
  boolean(const ConnectionConfiguration& configuration, std::string_view key, bool defaultValue) {
    std::optional<std::string_view> value = configuration.parameter(key);
    if(!value) {
      return defaultValue;
    }
    if(*value != "true" && *value != "false") {
      throw MsgException("Messaging configuration " + configuration.name + ": invalid " + std::string(key) + " '"
			 + std::string(*value) + "'");
    }
    return *value == "true";
  }

  /*!
   * Error description
   *
   * \param error the librdkafka error code
   *
   * \return the description
   */
  std::string
  describe(rd_kafka_resp_err_t error) {
    return std::string(rd_kafka_err2str(error));
  }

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
    static Settings of(const ConnectionConfiguration& configuration) {
      Settings settings;
      settings.name = configuration.name;
      const std::string url(configuration.parameter("url").value_or("kafka://localhost:9092"));
      const auto invalid = [&configuration, &url](std::string_view why) {
	return MsgException("Messaging configuration " + configuration.name + ": invalid URL " + url + " ("
			    + std::string(why) + ')');
      };
      std::string_view rest(url);
      bool tls = false;
      if(rest.starts_with("kafka+ssl://")) {
	tls = true;
	rest.remove_prefix(12);
      } else if(rest.starts_with("kafka://")) {
	rest.remove_prefix(8);
      } else {
	throw invalid("kafka:// or kafka+ssl:// expected");
      }
      if(rest.ends_with('/')) {
	rest.remove_suffix(1);
      }
      std::optional<std::string> user;
      std::string password;
      const std::size_t at = rest.rfind('@');
      try {
	if(at != std::string_view::npos) {
	  std::string_view credentials = rest.substr(0, at);
	  const std::size_t colon = credentials.find(':');
	  user = percentDecode(credentials.substr(0, colon));
	  password = (colon == std::string_view::npos) ? std::string() : percentDecode(credentials.substr(colon + 1));
	  rest = rest.substr(at + 1);
	}
      } catch(const std::invalid_argument& error) {
	throw invalid(error.what());
      }
      if(rest.empty() || rest.find('/') != std::string_view::npos) {
	throw invalid("host");
      }
      settings.servers = std::string(rest);
      std::string_view queues = configuration.parameter("queues").value_or("consumer-group");
      if(queues == "share") {
	if(!anch::msg::kafka::shareGroupsAvailable()) {
	  throw MsgException("Messaging configuration " + configuration.name
			     + ": share groups are not available (librdkafka without share consumer)");
	}
	settings.queues = QueueMode::SHARE;
      } else if(queues != "consumer-group") {
	throw MsgException("Messaging configuration " + configuration.name + ": invalid queues '" + std::string(queues)
			   + "' (consumer-group or share)");
      }
      settings.groupPrefix = configuration.parameter("group-prefix").value_or("");
      settings.deadLetterTopic = configuration.parameter("dead-letter-topic").value_or("anch.msg.dead-letter");
      settings.createTopics = boolean(configuration, "create-topics", true);
      settings.partitions = integer(configuration, "partitions", -1, 100000);
      settings.replication = integer(configuration, "replication", -1, 1000);

      settings.properties.emplace_back("bootstrap.servers", settings.servers);
      settings.properties.emplace_back("client.id", "anch-msg");
      settings.properties.emplace_back("log.connection.close", "false");
      if(user) {
	settings.properties.emplace_back("security.protocol", tls ? "SASL_SSL" : "SASL_PLAINTEXT");
	settings.properties.emplace_back("sasl.mechanism", "PLAIN");
	settings.properties.emplace_back("sasl.username", *user);
	settings.properties.emplace_back("sasl.password", password);
      } else if(tls) {
	settings.properties.emplace_back("security.protocol", "SSL");
      }
      for(const auto& [key, value] : configuration.parameters) {
	if(key.starts_with("kafka.") && key.size() > 6) {
	  settings.overrides.emplace_back(key.substr(6), value);
	}
      }
      return settings;
    }
  };

  /*!
   * librdkafka log callback: log with anch-log
   *
   * \param level the syslog level
   * \param facility the facility
   * \param message the message
   */
  void
  logCallback(const rd_kafka_t*, int level, const char* facility, const char* message) {
    if(level <= 3) {
      logger().error("librdkafka ", facility, ": ", message);
    } else if(level == 4) {
      logger().warn("librdkafka ", facility, ": ", message);
    } else if(level <= 6) {
      logger().info("librdkafka ", facility, ": ", message);
    } else {
      logger().debug("librdkafka ", facility, ": ", message);
    }
  }

  /*!
   * Set a librdkafka property
   *
   * \param settings the settings
   * \param conf the configuration
   * \param key the property key
   * \param value the property value
   */
  void
  set(const Settings& settings, rd_kafka_conf_t* conf, const std::string& key, const std::string& value) {
    char error[512];
    if(rd_kafka_conf_set(conf, key.data(), value.data(), error, sizeof(error)) != RD_KAFKA_CONF_OK) {
      rd_kafka_conf_destroy(conf);
      throw MsgException("Messaging configuration " + settings.name + ": " + error);
    }
  }

  /*!
   * librdkafka configuration of a client
   *
   * \param settings the settings
   * \param specific the properties of the client, set before those of the configuration
   *
   * \return the configuration
   */
  rd_kafka_conf_t*
  makeConf(const Settings& settings, const std::vector<std::pair<std::string, std::string>>& specific) {
    rd_kafka_conf_t* conf = rd_kafka_conf_new();
    rd_kafka_conf_set_log_cb(conf, &logCallback);
    for(const auto& properties : {std::cref(settings.properties), std::cref(specific), std::cref(settings.overrides)}) {
      for(const auto& [key, value] : properties.get()) {
	set(settings, conf, key, value);
      }
    }
    return conf;
  }

  /*!
   * Delivery report of a sent message
   */
  struct Report {
    /*! \c true when the broker has answered */
    std::atomic<bool> done{false};
    /*! Error */
    rd_kafka_resp_err_t error = RD_KAFKA_RESP_ERR_NO_ERROR;
  };

  /*!
   * librdkafka delivery report callback
   *
   * \param message the sent message
   */
  void
  deliveryCallback(rd_kafka_t*, const rd_kafka_message_t* message, void*) {
    Report* report = static_cast<Report*>(message->_private);
    if(report != NULL) {
      report->error = message->err;
      report->done.store(true, std::memory_order_release);
    }
  }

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
    explicit PartitionList(int size = 1): list(rd_kafka_topic_partition_list_new(size)) {
      // Nothing to do
    }

    PartitionList(const PartitionList&) = delete;

    /*!
     * \ref PartitionList destructor
     */
    ~PartitionList() noexcept {
      rd_kafka_topic_partition_list_destroy(list);
    }

    /*!
     * Add a partition
     *
     * \param topic the topic
     * \param partition the partition
     * \param offset the offset
     */
    void add(const std::string& topic, int32_t partition, int64_t offset) {
      rd_kafka_topic_partition_list_add(list, topic.data(), partition)->offset = offset;
    }
  };

  /*!
   * Administration requests options and result queue
   */
  class Admin {
  public:
    /*! Options */
    rd_kafka_AdminOptions_t* options;
    /*! Result queue */
    rd_kafka_queue_t* queue;
    /*! Result event */
    rd_kafka_event_t* event;

    /*!
     * \ref Admin constructor
     *
     * \param handle the client
     * \param operation the operation
     */
    Admin(rd_kafka_t* handle, rd_kafka_admin_op_t operation):
      options(rd_kafka_AdminOptions_new(handle, operation)), queue(rd_kafka_queue_new(handle)), event(NULL) {
      char error[256];
      rd_kafka_AdminOptions_set_request_timeout(options, ADMIN_TIMEOUT_MS, error, sizeof(error));
    }

    Admin(const Admin&) = delete;

    /*!
     * \ref Admin destructor
     */
    ~Admin() noexcept {
      if(event != NULL) {
	rd_kafka_event_destroy(event);
      }
      rd_kafka_queue_destroy(queue);
      rd_kafka_AdminOptions_destroy(options);
    }

    /*!
     * Wait for the result
     *
     * \param what what is requested (errors)
     *
     * \return the event
     */
    rd_kafka_event_t* wait(std::string_view what) {
      event = rd_kafka_queue_poll(queue, ADMIN_TIMEOUT_MS + 5000);
      if(event == NULL) {
	throw MsgException("Kafka " + std::string(what) + ": no answer");
      }
      if(rd_kafka_event_error(event) != RD_KAFKA_RESP_ERR_NO_ERROR) {
	throw MsgException("Kafka " + std::string(what) + ": " + rd_kafka_event_error_string(event));
      }
      return event;
    }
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
    explicit Core(Settings config): settings(std::move(config)), producer(NULL), _topics(), _shareGroups(), _mutex() {
      rd_kafka_conf_t* conf = makeConf(settings, {{"enable.idempotence", "true"}});
      rd_kafka_conf_set_dr_msg_cb(conf, &deliveryCallback);
      char error[512];
      producer = rd_kafka_new(RD_KAFKA_PRODUCER, conf, error, sizeof(error));
      if(producer == NULL) {
	rd_kafka_conf_destroy(conf);
	throw MsgException("Messaging configuration " + settings.name + ": " + error);
      }
      const rd_kafka_metadata_t* metadata = NULL;
      const rd_kafka_resp_err_t res = rd_kafka_metadata(producer, 0, NULL, &metadata, CONNECT_TIMEOUT_MS);
      if(res != RD_KAFKA_RESP_ERR_NO_ERROR) {
	rd_kafka_destroy(producer);
	throw MsgException("Unable to connect to Kafka brokers " + settings.servers + ": " + describe(res), true);
      }
      rd_kafka_metadata_destroy(metadata);
    }

    Core(const Core&) = delete;

    /*!
     * \ref Core destructor: waits for the messages being sent
     */
    ~Core() noexcept {
      rd_kafka_flush(producer, COMMIT_TIMEOUT_MS);
      rd_kafka_destroy(producer);
    }

    /*!
     * Partitions of a topic, waiting for their leaders
     *
     * \param topic the topic
     *
     * \return the partitions, empty when the topic does not exist
     */
    std::vector<int32_t> partitions(const std::string& topic) {
      rd_kafka_topic_t* handle = rd_kafka_topic_new(producer, topic.data(), NULL);
      const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(ADMIN_TIMEOUT_MS);
      std::vector<int32_t> res;
      while(true) {
	const rd_kafka_metadata_t* metadata = NULL;
	rd_kafka_resp_err_t error = rd_kafka_metadata(producer, 0, handle, &metadata, ADMIN_TIMEOUT_MS);
	bool ready = false;
	res.clear();
	if(error == RD_KAFKA_RESP_ERR_NO_ERROR && metadata->topic_cnt == 1) {
	  const rd_kafka_metadata_topic_t& found = metadata->topics[0];
	  error = found.err;
	  if(error == RD_KAFKA_RESP_ERR_NO_ERROR && found.partition_cnt > 0) {
	    ready = true;
	    for(int i = 0 ; i < found.partition_cnt ; ++i) {
	      res.push_back(found.partitions[i].id);
	      ready = ready && found.partitions[i].leader >= 0 && found.partitions[i].err == RD_KAFKA_RESP_ERR_NO_ERROR;
	    }
	  }
	}
	if(metadata != NULL) {
	  rd_kafka_metadata_destroy(metadata);
	}
	if(ready) {
	  break;
	}
	if(std::chrono::steady_clock::now() > deadline) {
	  rd_kafka_topic_destroy(handle);
	  if(error == RD_KAFKA_RESP_ERR_UNKNOWN_TOPIC_OR_PART) {
	    return {};
	  }
	  throw MsgException("Kafka topic " + topic + " is not available: " + describe(error));
	}
	std::this_thread::sleep_for(std::chrono::milliseconds(100));
      }
      rd_kafka_topic_destroy(handle);
      return res;
    }

    /*!
     * \c true when a topic exists, without creating it (the metadata of one topic creates it when the broker
     * creates topics automatically)
     *
     * \param topic the topic
     *
     * \return \c true when it exists
     */
    bool exists(const std::string& topic) {
      const rd_kafka_metadata_t* metadata = NULL;
      const rd_kafka_resp_err_t error = rd_kafka_metadata(producer, 1, NULL, &metadata, ADMIN_TIMEOUT_MS);
      if(error != RD_KAFKA_RESP_ERR_NO_ERROR) {
	throw MsgException("Unable to read Kafka topics: " + describe(error));
      }
      bool res = false;
      for(int i = 0 ; i < metadata->topic_cnt && !res ; ++i) {
	res = (topic == metadata->topics[i].topic);
      }
      rd_kafka_metadata_destroy(metadata);
      return res;
    }

    /*!
     * Create a topic when it does not exist (\c create-topics ), check that it exists otherwise
     *
     * \param topic the topic
     */
    void ensureTopic(const std::string& topic) {
      {
	std::lock_guard<std::mutex> lock(_mutex);
	if(_topics.contains(topic)) {
	  return;
	}
      }
      if(settings.createTopics) {
	char error[512];
	rd_kafka_NewTopic_t* newTopic = rd_kafka_NewTopic_new(topic.data(), settings.partitions, settings.replication,
							      error, sizeof(error));
	if(newTopic == NULL) {
	  throw MsgException("Unable to create Kafka topic " + topic + ": " + error);
	}
	Admin admin(producer, RD_KAFKA_ADMIN_OP_CREATETOPICS);
	rd_kafka_CreateTopics(producer, &newTopic, 1, admin.options, admin.queue);
	rd_kafka_NewTopic_destroy(newTopic);
	rd_kafka_event_t* event = admin.wait("topic " + topic + " creation");
	std::size_t count = 0;
	const rd_kafka_topic_result_t** results =
	  rd_kafka_CreateTopics_result_topics(rd_kafka_event_CreateTopics_result(event), &count);
	for(std::size_t i = 0 ; i < count ; ++i) {
	  const rd_kafka_resp_err_t res = rd_kafka_topic_result_error(results[i]);
	  if(res != RD_KAFKA_RESP_ERR_NO_ERROR && res != RD_KAFKA_RESP_ERR_TOPIC_ALREADY_EXISTS) {
	    throw MsgException("Unable to create Kafka topic " + topic + ": "
			       + rd_kafka_topic_result_error_string(results[i]));
	  }
	}
      }
      if(!settings.createTopics && !exists(topic)) {
	throw MsgException("Kafka topic " + topic + " does not exist (create-topics=false)");
      }
      partitions(topic);
      std::lock_guard<std::mutex> lock(_mutex);
      _topics.insert(topic);
    }

    /*!
     * End offsets of the partitions of a topic
     *
     * \param topic the topic
     *
     * \return the offsets by partition
     */
    std::map<int32_t, int64_t> ends(const std::string& topic) {
      std::map<int32_t, int64_t> res;
      for(int32_t partition : partitions(topic)) {
	int64_t low = 0;
	int64_t high = 0;
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(ADMIN_TIMEOUT_MS);
	while(true) {
	  const rd_kafka_resp_err_t error = rd_kafka_query_watermark_offsets(producer, topic.data(), partition, &low,
									     &high, ADMIN_TIMEOUT_MS);
	  if(error == RD_KAFKA_RESP_ERR_NO_ERROR) {
	    break;
	  }
	  // Leaders of a new topic are not known by every broker yet
	  if((error != RD_KAFKA_RESP_ERR_NOT_LEADER_FOR_PARTITION && error != RD_KAFKA_RESP_ERR_LEADER_NOT_AVAILABLE
	      && error != RD_KAFKA_RESP_ERR_UNKNOWN_TOPIC_OR_PART) || std::chrono::steady_clock::now() > deadline) {
	    throw MsgException("Unable to read Kafka topic " + topic + " offsets: " + describe(error));
	  }
	  std::this_thread::sleep_for(std::chrono::milliseconds(100));
	}
	res[partition] = high;
      }
      return res;
    }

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
		 int64_t timestamp, Headers headers) {
      ensureTopic(topic);
      Report report;
      // librdkafka macros cast their arguments without parentheses
      const void* keyData = key ? key->data() : NULL;
      const std::size_t keySize = key ? key->size() : 0;
      void* value = const_cast<char*>(body.data());
      const std::size_t valueSize = body.size();
      while(true) {
	const rd_kafka_resp_err_t error = rd_kafka_producev(
	  producer,
	  RD_KAFKA_V_TOPIC(topic.data()),
	  RD_KAFKA_V_MSGFLAGS(RD_KAFKA_MSG_F_COPY),
	  RD_KAFKA_V_VALUE(value, valueSize),
	  RD_KAFKA_V_KEY(keyData, keySize),
	  RD_KAFKA_V_TIMESTAMP(timestamp),
	  RD_KAFKA_V_HEADERS(headers.get()),
	  RD_KAFKA_V_OPAQUE(&report),
	  RD_KAFKA_V_END);
	if(error == RD_KAFKA_RESP_ERR_NO_ERROR) {
	  // Headers are owned by the record
	  static_cast<void>(headers.release());
	  break;
	}
	if(error != RD_KAFKA_RESP_ERR__QUEUE_FULL) {
	  throw MsgException("Unable to send message to Kafka topic " + topic + ": " + describe(error));
	}
	rd_kafka_poll(producer, 10);
      }
      // Delivery reports are served by any sending thread: wait for this one
      while(!report.done.load(std::memory_order_acquire)) {
	rd_kafka_poll(producer, 10);
      }
      if(report.error != RD_KAFKA_RESP_ERR_NO_ERROR) {
	throw MsgException("Unable to send message to Kafka topic " + topic + ": " + describe(report.error));
      }
    }

    /*!
     * Delete a consumer group
     *
     * \param group the group
     * \param required \c true to report errors (but a missing group)
     */
    void deleteGroup(const std::string& group, bool required) {
      try {
	Admin admin(producer, RD_KAFKA_ADMIN_OP_DELETEGROUPS);
	rd_kafka_DeleteGroup_t* deleted = rd_kafka_DeleteGroup_new(group.data());
	rd_kafka_DeleteGroups(producer, &deleted, 1, admin.options, admin.queue);
	rd_kafka_DeleteGroup_destroy(deleted);
	rd_kafka_event_t* event = admin.wait("group " + group + " deletion");
	std::size_t count = 0;
	const rd_kafka_group_result_t** results =
	  rd_kafka_DeleteGroups_result_groups(rd_kafka_event_DeleteGroups_result(event), &count);
	for(std::size_t i = 0 ; i < count ; ++i) {
	  const rd_kafka_error_t* error = rd_kafka_group_result_error(results[i]);
	  if(error != NULL && rd_kafka_error_code(error) != RD_KAFKA_RESP_ERR_GROUP_ID_NOT_FOUND) {
	    throw MsgException("Unable to delete Kafka group " + group + ": " + rd_kafka_error_string(error));
	  }
	}
      } catch(const MsgException& error) {
	if(required) {
	  throw;
	}
	logger().warn(error.what());
      }
    }

#ifdef ANCH_MSG_KAFKA_SHARE
    /*!
     * Set the share group reset policy to the beginning of partitions, once by connection: queues keep the messages
     * sent before their first receiver
     *
     * \param group the share group
     */
    void shareFromBeginning(const std::string& group) {
      {
	std::lock_guard<std::mutex> lock(_mutex);
	if(_shareGroups.contains(group)) {
	  return;
	}
      }
      Admin admin(producer, RD_KAFKA_ADMIN_OP_INCREMENTALALTERCONFIGS);
      rd_kafka_ConfigResource_t* resource = rd_kafka_ConfigResource_new(RD_KAFKA_RESOURCE_GROUP, group.data());
      rd_kafka_error_t* error = rd_kafka_ConfigResource_add_incremental_config(
	resource, "share.auto.offset.reset", RD_KAFKA_ALTER_CONFIG_OP_TYPE_SET, "earliest");
      if(error != NULL) {
	const std::string description = rd_kafka_error_string(error);
	rd_kafka_error_destroy(error);
	rd_kafka_ConfigResource_destroy(resource);
	throw MsgException("Unable to configure Kafka share group " + group + ": " + description);
      }
      rd_kafka_IncrementalAlterConfigs(producer, &resource, 1, admin.options, admin.queue);
      rd_kafka_ConfigResource_destroy(resource);
      rd_kafka_event_t* event = admin.wait("share group " + group + " configuration");
      std::size_t count = 0;
      const rd_kafka_ConfigResource_t** results = rd_kafka_IncrementalAlterConfigs_result_resources(
	rd_kafka_event_IncrementalAlterConfigs_result(event), &count);
      for(std::size_t i = 0 ; i < count ; ++i) {
	if(rd_kafka_ConfigResource_error(results[i]) != RD_KAFKA_RESP_ERR_NO_ERROR) {
	  throw MsgException("Unable to configure Kafka share group " + group + ": "
			     + rd_kafka_ConfigResource_error_string(results[i]));
	}
      }
      std::lock_guard<std::mutex> lock(_mutex);
      _shareGroups.insert(group);
    }

#endif // ANCH_MSG_KAFKA_SHARE

    /*!
     * Consumer group name
     *
     * \param name the name without prefix
     *
     * \return the name
     */
    std::string group(std::string_view name) const {
      return settings.groupPrefix + std::string(name);
    }
  };

  /*!
   * Add a header
   *
   * \param headers the headers
   * \param name the header name
   * \param value the header value
   */
  void
  addHeader(rd_kafka_headers_t* headers, std::string_view name, std::string_view value) {
    rd_kafka_header_add(headers, name.data(), static_cast<ssize_t>(name.size()), value.data(),
			static_cast<ssize_t>(value.size()));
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
  encode(const anch::msg::Message& message, const anch::msg::SendOptions& options) {
    for(const auto& [name, value] : message.getProperties()) {
      if(reserved(name)) {
	throw MsgException("Message property name '" + name + "' is reserved by the Kafka driver");
      }
    }
    Headers res(rd_kafka_headers_new(8 + message.getProperties().size()), &rd_kafka_headers_destroy);
    rd_kafka_headers_t* headers = res.get();
    addHeader(headers, CONTENT_TYPE_HEADER, message.getContentType().toString());
    addHeader(headers, ID_HEADER, std::string(message.getId()));
    const auto time = static_cast<std::chrono::system_clock::time_point>(message.getTimestamp());
    addHeader(headers, TIMESTAMP_HEADER,
	      std::to_string(std::chrono::duration_cast<std::chrono::nanoseconds>(time.time_since_epoch()).count()));
    if(message.getCorrelationId()) {
      addHeader(headers, CORRELATION_HEADER, *message.getCorrelationId());
    }
    if(message.getReplyTo()) {
      addHeader(headers, REPLY_TO_HEADER, anch::msg::toString(*message.getReplyTo()));
    }
    if(options.timeToLive) {
      addHeader(headers, EXPIRATION_HEADER, std::to_string(millis(std::chrono::system_clock::now())
							     + options.timeToLive->count()));
    }
    for(const auto& [name, value] : message.getProperties()) {
      addHeader(headers, name, value);
    }
    return res;
  }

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
  decode(const rd_kafka_message_t* record) {
    std::map<std::string, std::string, std::less<>> headers;
    rd_kafka_headers_t* recordHeaders = NULL;
    if(rd_kafka_message_headers(record, &recordHeaders) == RD_KAFKA_RESP_ERR_NO_ERROR) {
      const char* name = NULL;
      const void* value = NULL;
      std::size_t size = 0;
      for(std::size_t i = 0 ; rd_kafka_header_get_all(recordHeaders, i, &name, &value, &size)
	    == RD_KAFKA_RESP_ERR_NO_ERROR ; ++i) {
	headers.emplace(name, (value == NULL) ? std::string() : std::string(static_cast<const char*>(value), size));
      }
    }
    const auto header = [&headers](std::string_view name) -> std::optional<std::string_view> {
      auto iter = headers.find(name);
      if(iter == headers.end()) {
	return std::nullopt;
      }
      return iter->second;
    };
    std::optional<anch::codec::MediaType> contentType;
    if(std::optional<std::string_view> type = header(CONTENT_TYPE_HEADER)) {
      contentType = anch::codec::MediaType::parse(*type);
    }
    Record res{anch::msg::Message(
	(record->payload == NULL) ? std::string() : std::string(static_cast<const char*>(record->payload), record->len),
	contentType.value_or(anch::codec::MediaType("application", "octet-stream")))};
    anch::msg::Message& message = res.message;
    if(std::optional<std::string_view> id = header(ID_HEADER)) {
      try {
	message.setId(anch::UUID(std::string(*id)));
      } catch(const std::invalid_argument&) {
	// Not sent by AnCH: identifier is not a UUID
      }
    }
    if(std::optional<std::string_view> nanos = header(TIMESTAMP_HEADER); nanos && integer(*nanos)) {
      message.setTimestamp(anch::date::DateTime(std::chrono::system_clock::time_point(
	std::chrono::duration_cast<std::chrono::system_clock::duration>(std::chrono::nanoseconds(*integer(*nanos))))));
    } else {
      rd_kafka_timestamp_type_t type;
      const int64_t timestamp = rd_kafka_message_timestamp(record, &type);
      if(timestamp >= 0) {
	message.setTimestamp(anch::date::DateTime(std::chrono::system_clock::time_point(
	  std::chrono::duration_cast<std::chrono::system_clock::duration>(std::chrono::milliseconds(timestamp)))));
      }
    }
    if(std::optional<std::string_view> correlation = header(CORRELATION_HEADER)) {
      message.setCorrelationId(std::string(*correlation));
    }
    if(std::optional<std::string_view> replyTo = header(REPLY_TO_HEADER)) {
      if(replyTo->starts_with("topic:")) {
	message.setReplyTo(anch::msg::Topic{std::string(replyTo->substr(6))});
      } else {
	message.setReplyTo(anch::msg::Queue{std::string(replyTo->starts_with("queue:") ? replyTo->substr(6) : *replyTo)});
      }
    }
    if(record->key != NULL) {
      message.setGroupKey(std::string(static_cast<const char*>(record->key), record->key_len));
    }
    for(const auto& [name, value] : headers) {
      if(!reserved(name)) {
	message.setProperty(name, value);
      }
    }
    if(std::optional<std::string_view> expiration = header(EXPIRATION_HEADER); expiration && integer(*expiration)) {
      res.expired = *integer(*expiration) <= millis(std::chrono::system_clock::now());
    }
    return res;
  }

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
	     int64_t offset) {
    Headers headers = encode(message, anch::msg::SendOptions{});
    addHeader(headers.get(), DEAD_LETTER_TOPIC_HEADER, topic);
    addHeader(headers.get(), DEAD_LETTER_PARTITION_HEADER, std::to_string(partition));
    addHeader(headers.get(), DEAD_LETTER_OFFSET_HEADER, std::to_string(offset));
    core.produce(core.settings.deadLetterTopic, message.getGroupKey(), message.getBody(),
		 millis(static_cast<std::chrono::system_clock::time_point>(message.getTimestamp())), std::move(headers));
  }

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
    GroupReceiver(std::shared_ptr<Core> core, const anch::msg::Source& source, anch::msg::Acknowledge acknowledge):
      anch::msg::Receiver(source, acknowledge, anch::msg::kafka::capabilities(core->settings.queues)),
      _core(std::move(core)), _topic(), _group(), _temporary(false), _starts(), _commit(true), _consumer(NULL),
      _partitions(), _lastId(0) {
      if(const anch::msg::Queue* queue = std::get_if<anch::msg::Queue>(&source)) {
	_topic = queue->name;
	_group = _core->group("queue." + queue->name);
	_core->ensureTopic(_topic);
      } else {
	const anch::msg::Subscription& subscription = std::get<anch::msg::Subscription>(source);
	_topic = subscription.topic.name;
	_temporary = subscription.name.empty();
	_commit = !_temporary;
	_group = _temporary ? _core->group("anch.temporary." + std::string(anch::UUID::random()))
	                    : _core->group(_topic + '.' + subscription.name);
	_core->ensureTopic(_topic);
	// Messages sent from now on: end of partitions, used when the group has no committed offset
	_starts = _core->ends(_topic);
      }
      std::vector<std::pair<std::string, std::string>> properties = {
	{"group.id", _group},
	{"auto.offset.reset", "earliest"},
	{"enable.auto.commit", _commit ? "true" : "false"},
	{"enable.auto.offset.store", "false"}
      };
#if RD_KAFKA_VERSION >= 0x020a0000
      // Consumer rebalance protocol (KIP-848, Kafka 4.0): assignments in a few hundred milliseconds
      properties.emplace_back("group.protocol", "consumer");
#endif
      rd_kafka_conf_t* conf = makeConf(_core->settings, properties);
      rd_kafka_conf_set_rebalance_cb(conf, &GroupReceiver::rebalance);
      rd_kafka_conf_set_opaque(conf, this);
      char error[512];
      _consumer = rd_kafka_new(RD_KAFKA_CONSUMER, conf, error, sizeof(error));
      if(_consumer == NULL) {
	rd_kafka_conf_destroy(conf);
	throw MsgException("Unable to create Kafka consumer of " + anch::msg::toString(source) + ": " + error);
      }
      rd_kafka_poll_set_consumer(_consumer);
      PartitionList topics;
      topics.add(_topic, RD_KAFKA_PARTITION_UA, RD_KAFKA_OFFSET_INVALID);
      const rd_kafka_resp_err_t res = rd_kafka_subscribe(_consumer, topics.list);
      if(res != RD_KAFKA_RESP_ERR_NO_ERROR) {
	rd_kafka_destroy(_consumer);
	throw MsgException("Unable to subscribe to Kafka topic " + _topic + ": " + describe(res));
      }
    }

    /*!
     * \ref GroupReceiver destructor
     */
    ~GroupReceiver() noexcept override {
      close();
    }

  protected:
    std::optional<anch::msg::Delivery> doReceive(std::chrono::milliseconds timeout) override {
      const auto deadline = std::chrono::steady_clock::now() + timeout;
      while(true) {
	const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
	  deadline - std::chrono::steady_clock::now());
	rd_kafka_message_t* record = rd_kafka_consumer_poll(_consumer, static_cast<int>(std::max(remaining.count(),
												 int64_t{0})));
	if(record == NULL) {
	  if(remaining.count() <= 0) {
	    checkFatal();
	    return std::nullopt;
	  }
	  continue;
	}
	if(record->err != RD_KAFKA_RESP_ERR_NO_ERROR) {
	  const std::string description = rd_kafka_message_errstr(record);
	  rd_kafka_message_destroy(record);
	  checkFatal();
	  logger().warn("Kafka consumer of ", _topic, ": ", description);
	  continue;
	}
	const int32_t partition = record->partition;
	const int64_t offset = record->offset;
	Record received = decode(record);
	rd_kafka_message_destroy(record);
	Partition& state = _partitions[partition];
	const uint64_t id = ++_lastId;
	state.delivered.insert_or_assign(offset, Delivered{id, false});
	if(received.expired) {
	  settle(partition, offset, id);
	  continue;
	}
	auto count = state.deliveries.find(offset);
	const uint32_t deliveries = 1 + ((count == state.deliveries.end()) ? 0 : count->second);
	return makeDelivery(std::move(received.message), deliveries, GroupToken{partition, offset, id});
      }
    }

    void doAcknowledge(const anch::msg::Delivery& delivery) override {
      const GroupToken& token = std::any_cast<const GroupToken&>(tokenOf(delivery));
      settle(token.partition, token.offset, token.id);
    }

    void doReject(const anch::msg::Delivery& delivery, bool requeue) override {
      const GroupToken& token = std::any_cast<const GroupToken&>(tokenOf(delivery));
      if(!current(token)) {
	return;
      }
      if(!requeue) {
	deadLetter(*_core, delivery.message(), _topic, token.partition, token.offset);
	settle(token.partition, token.offset, token.id);
	return;
      }
      // Read again from this message: the following messages of the partition are delivered again too
      Partition& state = _partitions[token.partition];
      for(auto iter = state.delivered.lower_bound(token.offset) ; iter != state.delivered.end() ; ) {
	++state.deliveries[iter->first];
	iter = state.delivered.erase(iter);
      }
      PartitionList position;
      position.add(_topic, token.partition, token.offset);
      rd_kafka_error_t* error = rd_kafka_seek_partitions(_consumer, position.list, COMMIT_TIMEOUT_MS);
      if(error == NULL && position.list->elems[0].err != RD_KAFKA_RESP_ERR_NO_ERROR) {
	throw MsgException("Unable to read again Kafka topic " + _topic + ": " + describe(position.list->elems[0].err));
      }
      if(error != NULL) {
	const std::string description = rd_kafka_error_string(error);
	rd_kafka_error_destroy(error);
	throw MsgException("Unable to read again Kafka topic " + _topic + ": " + description);
      }
    }

    void doClose() override {
      if(_consumer == NULL) {
	return;
      }
      if(_commit) {
	rd_kafka_commit(_consumer, NULL, 0);
      }
      rd_kafka_consumer_close(_consumer);
      rd_kafka_destroy(_consumer);
      _consumer = NULL;
      if(_temporary) {
	_core->deleteGroup(_group, false);
      }
    }

  private:
    /*!
     * Raise an exception on fatal consumer error
     */
    void checkFatal() {
      char error[512];
      if(rd_kafka_fatal_error(_consumer, error, sizeof(error)) != RD_KAFKA_RESP_ERR_NO_ERROR) {
	throw MsgException("Kafka consumer of " + _topic + ": " + error, true);
      }
    }

    /*!
     * \c true when a delivery is still pending (not delivered again, partition still assigned)
     *
     * \param token the delivery token
     *
     * \return \c true when it is pending
     */
    bool current(const GroupToken& token) const {
      auto partition = _partitions.find(token.partition);
      if(partition == _partitions.end()) {
	return false;
      }
      auto delivered = partition->second.delivered.find(token.offset);
      return delivered != partition->second.delivered.end() && delivered->second.id == token.id
	&& !delivered->second.settled;
    }

    /*!
     * Acknowledge a message and store the position of the partition after its acknowledged messages
     *
     * \param partition the partition
     * \param offset the offset
     * \param id the delivery identifier
     */
    void settle(int32_t partition, int64_t offset, uint64_t id) {
      if(!current(GroupToken{partition, offset, id})) {
	logger().debug("Kafka topic ", _topic, ": message ", offset, " of partition ", partition,
		       " is delivered again or its partition is not assigned anymore");
	return;
      }
      Partition& state = _partitions[partition];
      state.delivered[offset].settled = true;
      std::optional<int64_t> last;
      while(!state.delivered.empty() && state.delivered.begin()->second.settled) {
	last = state.delivered.begin()->first;
	state.deliveries.erase(*last);
	state.delivered.erase(state.delivered.begin());
      }
      if(last && _commit) {
	PartitionList position;
	position.add(_topic, partition, *last + 1);
	const rd_kafka_resp_err_t error = rd_kafka_offsets_store(_consumer, position.list);
	if(error != RD_KAFKA_RESP_ERR_NO_ERROR) {
	  logger().debug("Kafka topic ", _topic, ": position of partition ", partition, " not stored: ",
			 describe(error));
	}
      }
    }

    /*!
     * Partitions assignment
     *
     * \param partitions the assigned partitions
     */
    void assign(rd_kafka_topic_partition_list_t* partitions) {
      if(!_starts.empty()) {
	// Subscriptions: partitions without committed offset start at the end they had when the receiver was created
	if(_commit) {
	  rd_kafka_committed(_consumer, partitions, COMMIT_TIMEOUT_MS);
	}
	PartitionList started;
	for(int i = 0 ; i < partitions->cnt ; ++i) {
	  rd_kafka_topic_partition_t& partition = partitions->elems[i];
	  if(partition.offset < 0) {
	    auto start = _starts.find(partition.partition);
	    partition.offset = (start == _starts.end()) ? RD_KAFKA_OFFSET_BEGINNING : start->second;
	    if(start != _starts.end()) {
	      started.add(_topic, partition.partition, start->second);
	    }
	  }
	}
	apply(partitions, true);
	if(_commit && started.list->cnt > 0) {
	  // Durable subscription: keep its start for the next receivers
	  const rd_kafka_resp_err_t error = rd_kafka_commit(_consumer, started.list, 0);
	  if(error != RD_KAFKA_RESP_ERR_NO_ERROR) {
	    logger().warn("Kafka subscription ", _group, ": start position not committed: ", describe(error));
	  }
	}
      } else {
	apply(partitions, true);
      }
      for(int i = 0 ; i < partitions->cnt ; ++i) {
	_partitions[partitions->elems[i].partition];
      }
    }

    /*!
     * Partitions revocation
     *
     * \param partitions the revoked partitions
     */
    void revoke(rd_kafka_topic_partition_list_t* partitions) {
      if(_commit) {
	rd_kafka_commit(_consumer, NULL, 0);
      }
      for(int i = 0 ; i < partitions->cnt ; ++i) {
	_partitions.erase(partitions->elems[i].partition);
      }
      apply(partitions, false);
    }

    /*!
     * Apply an assignment change with the group rebalance protocol
     *
     * \param partitions the partitions
     * \param assigned \c true when they are assigned
     */
    void apply(rd_kafka_topic_partition_list_t* partitions, bool assigned) {
      if(std::string_view(rd_kafka_rebalance_protocol(_consumer)) == "COOPERATIVE") {
	rd_kafka_error_t* error = assigned ? rd_kafka_incremental_assign(_consumer, partitions)
	                                   : rd_kafka_incremental_unassign(_consumer, partitions);
	if(error != NULL) {
	  logger().warn("Kafka consumer of ", _topic, ": ", rd_kafka_error_string(error));
	  rd_kafka_error_destroy(error);
	}
      } else {
	rd_kafka_assign(_consumer, assigned ? partitions : NULL);
      }
    }

    /*!
     * librdkafka rebalance callback
     *
     * \param error assignment or revocation
     * \param partitions the partitions
     * \param opaque the receiver
     */
    static void rebalance(rd_kafka_t*, rd_kafka_resp_err_t error, rd_kafka_topic_partition_list_t* partitions,
			  void* opaque) {
      GroupReceiver* receiver = static_cast<GroupReceiver*>(opaque);
      if(error == RD_KAFKA_RESP_ERR__ASSIGN_PARTITIONS) {
	receiver->assign(partitions);
      } else {
	receiver->revoke(partitions);
      }
    }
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
    ShareReceiver(std::shared_ptr<Core> core, const anch::msg::Queue& queue, anch::msg::Acknowledge acknowledge):
      anch::msg::Receiver(queue, acknowledge, anch::msg::kafka::capabilities(core->settings.queues)),
      _core(std::move(core)), _topic(queue.name), _consumer(NULL), _batch(NULL), _next(0), _pending() {
      const std::string group = _core->group("queue." + queue.name);
      _core->ensureTopic(_topic);
      _core->shareFromBeginning(group);
      rd_kafka_conf_t* conf = makeConf(_core->settings, {
	  {"group.id", group},
	  {"share.acknowledgement.mode", "explicit"}
	});
      char error[512];
      _consumer = rd_kafka_share_consumer_new(conf, error, sizeof(error));
      if(_consumer == NULL) {
	rd_kafka_conf_destroy(conf);
	throw MsgException("Unable to create Kafka share consumer of queue " + queue.name + ": " + error);
      }
      PartitionList topics;
      topics.add(_topic, RD_KAFKA_PARTITION_UA, RD_KAFKA_OFFSET_INVALID);
      const rd_kafka_resp_err_t res = rd_kafka_share_subscribe(_consumer, topics.list);
      if(res != RD_KAFKA_RESP_ERR_NO_ERROR) {
	rd_kafka_share_destroy(_consumer);
	throw MsgException("Unable to subscribe to Kafka topic " + _topic + ": " + describe(res));
      }
    }

    /*!
     * \ref ShareReceiver destructor
     */
    ~ShareReceiver() noexcept override {
      close();
    }

  protected:
    std::optional<anch::msg::Delivery> doReceive(std::chrono::milliseconds timeout) override {
      const auto deadline = std::chrono::steady_clock::now() + timeout;
      while(true) {
	while(_batch != NULL && _next < rd_kafka_messages_count(_batch)) {
	  rd_kafka_message_t* record = rd_kafka_messages_get(_batch, _next++);
	  if(record->err != RD_KAFKA_RESP_ERR_NO_ERROR) {
	    // Acknowledged by librdkafka according to the error
	    logger().warn("Kafka share consumer of ", _topic, ": ", rd_kafka_message_errstr(record));
	    continue;
	  }
	  Record received = decode(record);
	  if(received.expired) {
	    acknowledge(record->partition, record->offset, RD_KAFKA_SHARE_ACKNOWLEDGE_TYPE_ACCEPT);
	    continue;
	  }
	  _pending.emplace(record->partition, record->offset);
	  const int16_t count = rd_kafka_message_delivery_count(record);
	  return makeDelivery(std::move(received.message), count < 1 ? 1U : static_cast<uint32_t>(count),
			      ShareToken{record->partition, record->offset});
	}
	if(!_pending.empty()) {
	  throw MsgException("Kafka share consumer of " + _topic
			     + ": previous messages have to be acknowledged or rejected before receiving new ones");
	}
	if(_batch != NULL) {
	  rd_kafka_messages_destroy(_batch);
	  _batch = NULL;
	  _next = 0;
	}
	const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
	  deadline - std::chrono::steady_clock::now());
	if(remaining.count() < 0) {
	  return std::nullopt;
	}
	rd_kafka_error_t* error = rd_kafka_share_poll(_consumer, static_cast<int>(remaining.count()), &_batch);
	if(error != NULL) {
	  const std::string description = rd_kafka_error_string(error);
	  const bool fatal = rd_kafka_error_is_fatal(error);
	  rd_kafka_error_destroy(error);
	  if(fatal) {
	    throw MsgException("Kafka share consumer of " + _topic + ": " + description, true);
	  }
	  logger().warn("Kafka share consumer of ", _topic, ": ", description);
	}
	if(remaining.count() == 0 && (_batch == NULL || rd_kafka_messages_count(_batch) == 0)) {
	  return std::nullopt;
	}
      }
    }

    void doAcknowledge(const anch::msg::Delivery& delivery) override {
      const ShareToken& token = std::any_cast<const ShareToken&>(tokenOf(delivery));
      settle(token, RD_KAFKA_SHARE_ACKNOWLEDGE_TYPE_ACCEPT);
    }

    void doReject(const anch::msg::Delivery& delivery, bool requeue) override {
      const ShareToken& token = std::any_cast<const ShareToken&>(tokenOf(delivery));
      if(requeue) {
	settle(token, RD_KAFKA_SHARE_ACKNOWLEDGE_TYPE_RELEASE);
      } else {
	deadLetter(*_core, delivery.message(), _topic, token.partition, token.offset);
	settle(token, RD_KAFKA_SHARE_ACKNOWLEDGE_TYPE_ACCEPT);
      }
    }

    void doClose() override {
      if(_consumer == NULL) {
	return;
      }
      // Messages which are not processed are released: delivered again without waiting for their lock expiration
      for(const auto& [partition, offset] : _pending) {
	acknowledge(partition, offset, RD_KAFKA_SHARE_ACKNOWLEDGE_TYPE_RELEASE);
      }
      _pending.clear();
      while(_batch != NULL && _next < rd_kafka_messages_count(_batch)) {
	rd_kafka_message_t* record = rd_kafka_messages_get(_batch, _next++);
	if(record->err == RD_KAFKA_RESP_ERR_NO_ERROR) {
	  acknowledge(record->partition, record->offset, RD_KAFKA_SHARE_ACKNOWLEDGE_TYPE_RELEASE);
	}
      }
      rd_kafka_error_t* error = rd_kafka_share_consumer_close(_consumer);
      if(error != NULL) {
	logger().warn("Kafka share consumer of ", _topic, ": ", rd_kafka_error_string(error));
	rd_kafka_error_destroy(error);
      }
      if(_batch != NULL) {
	rd_kafka_messages_destroy(_batch);
	_batch = NULL;
      }
      rd_kafka_share_destroy(_consumer);
      _consumer = NULL;
    }

  private:
    /*!
     * Acknowledge a delivered message
     *
     * \param token the delivery token
     * \param type the acknowledgement type
     */
    void settle(const ShareToken& token, rd_kafka_share_AcknowledgeType_t type) {
      if(_pending.erase({token.partition, token.offset}) == 0) {
	return;
      }
      acknowledge(token.partition, token.offset, type);
      rd_kafka_error_t* error = rd_kafka_share_commit_async(_consumer);
      if(error != NULL) {
	logger().warn("Kafka share consumer of ", _topic, ": ", rd_kafka_error_string(error));
	rd_kafka_error_destroy(error);
      }
    }

    /*!
     * Acknowledge a message
     *
     * \param partition the partition
     * \param offset the offset
     * \param type the acknowledgement type
     */
    void acknowledge(int32_t partition, int64_t offset, rd_kafka_share_AcknowledgeType_t type) {
      const rd_kafka_resp_err_t error = rd_kafka_share_acknowledge_offset(_consumer, _topic.data(), partition, offset,
									  type);
      if(error != RD_KAFKA_RESP_ERR_NO_ERROR) {
	logger().warn("Kafka share consumer of ", _topic, ": message ", offset, " of partition ", partition,
		      " not acknowledged: ", describe(error));
      }
    }
  };
#endif // ANCH_MSG_KAFKA_SHARE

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

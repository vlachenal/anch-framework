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

namespace anch::msg::kafka::detail {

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

  PartitionList::PartitionList(int size): list(rd_kafka_topic_partition_list_new(size)) {
    // Nothing to do
  }

  PartitionList::~PartitionList() noexcept {
    rd_kafka_topic_partition_list_destroy(list);
  }

  void
  PartitionList::add(const std::string& topic, int32_t partition, int64_t offset) {
    rd_kafka_topic_partition_list_add(list, topic.data(), partition)->offset = offset;
  }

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

  Core::Core(Settings config): settings(std::move(config)), producer(NULL), _topics(), _shareGroups(), _mutex() {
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

  Core::~Core() noexcept {
    rd_kafka_flush(producer, COMMIT_TIMEOUT_MS);
    rd_kafka_destroy(producer);
  }

  std::vector<int32_t>
  Core::partitions(const std::string& topic) {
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

  bool
  Core::exists(const std::string& topic) {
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

  void
  Core::ensureTopic(const std::string& topic) {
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

  std::map<int32_t, int64_t>
  Core::ends(const std::string& topic) {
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

  void
  Core::produce(const std::string& topic, const std::optional<std::string>& key, const std::string& body,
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

  void
  Core::deleteGroup(const std::string& group, bool required) {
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
  void
  Core::shareFromBeginning(const std::string& group) {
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
  std::string
  Core::group(std::string_view name) const {
    return settings.groupPrefix + std::string(name);
  }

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
    addHeader(headers, TIMESTAMP_HEADER, std::to_string(anch::msg::driver::nanos(time)));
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

}

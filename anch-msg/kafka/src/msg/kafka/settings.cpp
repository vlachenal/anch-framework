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

  Settings
  Settings::of(const ConnectionConfiguration& configuration) {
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
	user = urlDecode(credentials.substr(0, colon));
	password = (colon == std::string_view::npos) ? std::string() : urlDecode(credentials.substr(colon + 1));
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
    settings.createTopics = configuration.boolean("create-topics", true);
    settings.partitions = static_cast<int>(configuration.integer("partitions", -1, 1, 100000));
    settings.replication = static_cast<int>(configuration.integer("replication", -1, 1, 1000));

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

  void
  set(const Settings& settings, rd_kafka_conf_t* conf, const std::string& key, const std::string& value) {
    char error[512];
    if(rd_kafka_conf_set(conf, key.data(), value.data(), error, sizeof(error)) != RD_KAFKA_CONF_OK) {
      rd_kafka_conf_destroy(conf);
      throw MsgException("Messaging configuration " + settings.name + ": " + error);
    }
  }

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

}

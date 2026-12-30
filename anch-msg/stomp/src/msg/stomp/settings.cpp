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

namespace anch::msg::stomp::detail {

  Settings
  Settings::of(const ConnectionConfiguration& configuration) {
    Settings settings;
    settings.name = configuration.name;
    const std::string url(configuration.parameter("url").value_or("stomp://guest:guest@localhost:61613/"));
    const auto invalid = [&configuration, &url](std::string_view why) {
      return MsgException("Messaging configuration " + configuration.name + ": invalid URL " + url + " ("
			  + std::string(why) + ')');
    };
    std::string_view rest;
    bool secure = false;
    for(std::string_view scheme : {"stomp://", "stomp+ssl://", "stomps://"}) {
      if(url.starts_with(scheme)) {
	rest = std::string_view(url).substr(scheme.size());
	secure = (scheme != "stomp://");
	break;
      }
    }
    if(rest.data() == NULL) {
      throw invalid("stomp:// or stomp+ssl:// expected");
    }
    const std::size_t slash = rest.find('/');
    std::string_view authority = rest.substr(0, slash);
    std::string_view path = (slash == std::string_view::npos) ? std::string_view() : rest.substr(slash + 1);
    try {
      const std::size_t at = authority.rfind('@');
      if(at != std::string_view::npos) {
	std::string_view user = authority.substr(0, at);
	const std::size_t colon = user.find(':');
	settings.login = urlDecode(user.substr(0, colon));
	settings.passcode = (colon == std::string_view::npos) ? std::string() : urlDecode(user.substr(colon + 1));
	authority = authority.substr(at + 1);
      }
      const std::size_t colon = authority.rfind(':');
      settings.host = std::string(authority.substr(0, colon));
      settings.port = secure ? 61614 : 61613;
      if(colon != std::string_view::npos) {
	std::string_view port = authority.substr(colon + 1);
	const auto [ptr, error] = std::from_chars(port.data(), port.data() + port.size(), settings.port);
	if(error != std::errc() || ptr != port.data() + port.size() || settings.port == 0) {
	  throw invalid("port");
	}
      }
      settings.vhost = urlDecode(path);
    } catch(const std::invalid_argument& error) {
      throw invalid(error.what());
    }
    if(settings.host.empty()) {
      throw invalid("host");
    }
    settings.broker = anch::msg::stomp::brokerOf(configuration.parameter("broker").value_or("rabbitmq"));
    if(settings.vhost.empty()) {
      settings.vhost = (settings.broker == Broker::RABBITMQ) ? "/" : settings.host;
    }
    settings.prefetch = configuration.integer("prefetch", 10, 0, 65535);
    settings.receipts = configuration.boolean("receipts", true);
    settings.persistent = configuration.boolean("persistent", true);
    std::string_view dlq;
    switch(settings.broker) {
    case Broker::ACTIVEMQ:
      dlq = "ActiveMQ.DLQ";
      break;
    case Broker::ARTEMIS:
      dlq = "DLQ";
      break;
    default:
      dlq = "anch.msg.dead-letter";
    }
    settings.deadLetterQueue = configuration.parameter("dead-letter-queue").value_or(dlq);
    if(configuration.parameter("queue-expires")) {
      settings.queueExpires = configuration.integer("queue-expires", 0, 0, INT32_MAX);
    }
    settings.clientId = configuration.parameter("client-id").value_or("anch");
    settings.tls = tlsContext(configuration, secure);
    return settings;
  }

  std::shared_ptr<const anch::crypto::TlsContext>
  Settings::tlsContext(const ConnectionConfiguration& configuration,
			bool secure) {
    const auto error = [&configuration](const std::string& message) {
      return MsgException("Messaging configuration " + configuration.name + ": " + message);
    };
    if(!secure) {
      if(std::optional<std::string> key = anch::network::tlsParameter(configuration.parameters)) {
	throw error(*key + " needs a stomp+ssl URL");
      }
      return nullptr;
    }
    anch::crypto::TlsOptions options;
    try {
      options = anch::network::tlsOptions(configuration.parameters);
    } catch(const std::invalid_argument& invalid) {
      throw error(invalid.what());
    }
    if(!options.verify) {
      anch::log::LoggerFactory::getLogger("anch::msg::stomp")
	.warn("Messaging configuration ", configuration.name, ": broker certificate is not checked (tls-verify=false)");
    }
    try {
      return anch::crypto::TlsContext::client(options);
    } catch(const anch::crypto::TlsException& tlsError) {
      throw error(std::string("invalid TLS configuration: ") + tlsError.what());
    }
  }

}

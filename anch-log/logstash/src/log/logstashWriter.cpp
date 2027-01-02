/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2012 Vincent Lachenal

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
#include "log/logstashWriter.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <iostream>
#include <limits>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "log/detail/logstashSender.hpp"
#include "log/detail/size.hpp"

#include "crypto/tls.hpp"
#include "network/tlsParameters.hpp"

using anch::conf::Section;
using anch::log::LogstashWriter;
using anch::log::detail::LogstashSender;
using anch::log::detail::LogstashSettings;

namespace {

  // End of the application +
  /*!
   * Senders which are not stopped.\n
   * Writers are destroyed after the cleaning of OpenSSL, which is registered by its first use: a TLS connection could
   * not send the last messages any more. The senders are stopped before, by a static object created after this first
   * use.
   */
  struct Senders {
    /*! Protects \c senders */
    std::mutex mutex;
    /*! The senders */
    std::vector<LogstashSender*> senders;
  };

  /*!
   * Get the senders
   *
   * \return the senders (never destroyed: writers are destroyed after the static objects of this file)
   */
  Senders&
  liveSenders() {
    static Senders* const senders = new Senders();
    return *senders;
  }

  /*!
   * \brief Stop the senders when it is destroyed
   */
  struct Closer {
    /*! \ref Closer destructor */
    ~Closer() {
      Senders& live = liveSenders();
      std::lock_guard<std::mutex> lock(live.mutex);
      for(LogstashSender* sender : live.senders) {
	sender->stop();
      }
    }
  };
  // End of the application -

  // Configuration +
  /*!
   * Read an integer option
   *
   * \param conf the configuration
   * \param name the option name
   * \param value the default value, \c std::nullopt when the option is mandatory
   * \param min the minimum value
   * \param max the maximum value
   *
   * \return the value
   */
  int
  integer(const Section& conf, const std::string& name, std::optional<int> value, int min, int max) {
    const std::optional<std::string> text = conf.getValue<std::string>(name);
    if(!text) {
      if(!value) {
	throw std::invalid_argument("Logstash writer: " + name + " is missing");
      }
      return *value;
    }
    int res = 0;
    const char* const end = text->data() + text->size();
    const auto [ptr, error] = std::from_chars(text->data(), end, res);
    if(error != std::errc() || ptr != end || res < min || res > max) {
      throw std::invalid_argument("Logstash writer: invalid " + name + ": " + *text);
    }
    return res;
  }

  /*!
   * Read a duration in milliseconds
   *
   * \param conf the configuration
   * \param name the option name
   * \param value the default value
   * \param min the minimum value
   *
   * \return the duration
   */
  std::chrono::milliseconds
  duration(const Section& conf, const std::string& name, int value, int min) {
    return std::chrono::milliseconds(integer(conf, name, value, min, std::numeric_limits<int>::max()));
  }

  /*!
   * Read the TLS options
   *
   * \param conf the configuration
   *
   * \return the TLS context, \c nullptr without TLS
   */
  std::shared_ptr<const anch::crypto::TlsContext>
  tlsContext(const Section& conf) {
    const auto parameters = conf.getAllValues();
    if(!conf.getValue<bool>("tls", false)) {
      if(const std::optional<std::string> key = anch::network::tlsParameter(parameters)) {
	throw std::invalid_argument("Logstash writer: " + *key + " needs tls=true");
      }
      return nullptr;
    }
    try {
      const anch::crypto::TlsOptions options = anch::network::tlsOptions(parameters);
      if(!options.verify) {
	std::cerr << "Logstash writer: server certificate is not checked (tls-verify=false)" << std::endl;
      }
      return anch::crypto::TlsContext::client(options);
    } catch(const std::invalid_argument& error) {
      throw std::invalid_argument(std::string("Logstash writer: ") + error.what());
    } catch(const anch::crypto::TlsException& error) {
      throw std::invalid_argument(std::string("Logstash writer: invalid TLS configuration: ") + error.what());
    }
  }

  /*!
   * Configuration with the \c logstash format
   *
   * \param conf the configuration
   *
   * \return the configuration
   */
  Section
  withFormat(const Section& conf) {
    if(conf.getValue<std::string>("format", "logstash") != "logstash") {
      throw std::invalid_argument("Logstash writer: the only format is logstash");
    }
    Section section(conf);
    section.putValue("format", "logstash");
    return section;
  }
  // Configuration -

}

// Constructors +
LogstashWriter::LogstashWriter(const Section& conf): Writer(withFormat(conf)), _sender() {
  LogstashSettings settings;
  settings.host = conf.getValue<std::string>("host", "");
  if(settings.host.empty()) {
    throw std::invalid_argument("Logstash writer: host is missing");
  }
  settings.port = static_cast<std::uint16_t>(integer(conf, "port", std::nullopt, 1, 65535));
  settings.queueSize = anch::log::detail::parseSize("queue size", conf.getValue<std::string>("queue-size", "8M"));
  settings.timeout = duration(conf, "timeout", 3000, 1);
  settings.retryDelay = duration(conf, "retry-delay", 5000, 1);
  settings.stopTimeout = duration(conf, "stop-timeout", 2000, 0);
  settings.tls = tlsContext(conf);
  settings.appendLost = [this](std::uint64_t lost, std::string& lines) {
    const std::string message = std::to_string(lost) + " messages lost: the queue was full";
    format(anch::log::Record{"anch::log::logstash", anch::log::Level::WARN, message}, lines);
    lines += '\n';
  };
  static const Closer closer; // after the first use of OpenSSL: destroyed before its cleaning
  _sender = std::make_unique<LogstashSender>(std::move(settings));
  Senders& live = liveSenders();
  std::lock_guard<std::mutex> lock(live.mutex);
  live.senders.push_back(_sender.get());
}
// Constructors -

// Destructor +
LogstashWriter::~LogstashWriter() {
  {
    Senders& live = liveSenders();
    std::lock_guard<std::mutex> lock(live.mutex);
    std::erase(live.senders, _sender.get());
  }
  _sender->stop();
}
// Destructor -

// Methods +
void
LogstashWriter::write(const anch::log::Record& record) {
  static thread_local std::string line; // its memory is kept between messages
  line.clear();
  format(record, line);
  line += '\n';
  _sender->push(line);
}
// Methods -

// Module +
/*!
 * Create a writer: entry point of the module (see \ref anch::log::WriterRegistry::load )
 *
 * \param conf the writer's configuration
 *
 * \return the writer
 */
extern "C" ANCH_LOG_LOGSTASH_EXPORT anch::log::Writer*
anch_log_create_writer(const anch::conf::Section& conf) {
  return new LogstashWriter(conf);
}
// Module -

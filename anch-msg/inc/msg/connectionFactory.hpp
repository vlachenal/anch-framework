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

#include "anch-msg-export.hpp"

#include "msg/connection.hpp"
#include "conf/section.hpp"

#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace anch::msg {

  /*!
   * \brief Connection configuration
   *
   * Read from the \c anch::msg.\<name\> sections of anch-conf:
   * \code{.ini}
   * [anch::msg.events]
   * driver=RabbitMQ
   * url=amqp://guest:guest@localhost:5672/
   * \endcode
   * Every key but \c driver is a driver parameter, even when it contains \c '.' ( \c kafka.linger.ms ).
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  struct ANCH_MSG_EXPORT ConnectionConfiguration {

    /*! Configuration name */
    std::string name{};

    /*! Driver name (case is ignored): \c memory , \c RabbitMQ , ... */
    std::string driver{};

    /*! Driver parameters */
    std::map<std::string, std::string, std::less<>> parameters{};

    /*!
     * Parameter getter
     *
     * \param key the parameter key
     *
     * \return the parameter value, if any
     */
    std::optional<std::string_view> parameter(std::string_view key) const;

    /*!
     * Integer parameter
     *
     * \param key the parameter key
     * \param defaultValue the value when the parameter is not set (not checked)
     * \param min the minimum value
     * \param max the maximum value
     *
     * \return the parameter value
     *
     * \throw anch::msg::MsgException the value is not an integer in [ \c min , \c max ]
     *
     * \since 0.4
     */
    int64_t integer(std::string_view key, int64_t defaultValue, int64_t min,
		    int64_t max = std::numeric_limits<int64_t>::max()) const;

    /*!
     * Boolean parameter: \c true or \c false
     *
     * \param key the parameter key
     * \param defaultValue the value when the parameter is not set
     *
     * \return the parameter value
     *
     * \throw anch::msg::MsgException the value is neither \c true nor \c false
     *
     * \since 0.4
     */
    bool boolean(std::string_view key, bool defaultValue) const;

  };

  /*!
   * \brief Driver: connection constructor
   *
   * \since 0.3
   */
  using Driver = std::function<std::shared_ptr<anch::msg::Connection>(const anch::msg::ConnectionConfiguration&)>;

  /*!
   * \brief Connections factory
   *
   * Connections are created by their driver:
   * - \c memory : \ref MemoryBroker of the process, one per \c broker parameter (\c default by default) ;
   * - drivers registered with \ref registerDriver (drivers linked with the application, static libraries) ;
   * - other drivers are loaded from the \c libanch-msg-\<driver\>.so library (driver name in lower case), which
   *   exports \c anch_msg_create_connection .
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_MSG_EXPORT ConnectionFactory {

    // Attributes +
  private:
    /*! Configurations by name */
    std::map<std::string, anch::msg::ConnectionConfiguration, std::less<>> _configurations;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref ConnectionFactory constructor without configuration
     */
    ConnectionFactory();

    /*!
     * \ref ConnectionFactory constructor
     *
     * \param section the \c anch::msg configuration section: each sub-section with a \c driver key is a connection
     *        configuration
     */
    explicit ConnectionFactory(const anch::conf::Section& section);
    // Constructors -

    // Methods +
  public:
    /*!
     * Build a factory with the \c anch::msg section of the loaded configuration (anch-conf)
     *
     * \return the factory, without configuration when there is no \c anch::msg section
     *
     * \throw anch::conf::ConfError when the configuration has not been loaded
     */
    static ConnectionFactory fromConfiguration();

    /*!
     * Add (or replace) a configuration
     *
     * \param configuration the configuration
     */
    void add(anch::msg::ConnectionConfiguration configuration);

    /*!
     * Configuration getter
     *
     * \param name the configuration name
     *
     * \return the configuration
     *
     * \throw anch::msg::MsgException when the configuration does not exist
     */
    const anch::msg::ConnectionConfiguration& configuration(std::string_view name) const;

    /*!
     * Create a connection
     *
     * \param name the configuration name
     *
     * \return the connection
     *
     * \throw anch::msg::MsgException when the configuration does not exist, when its driver is not found or when the
     *        connection fails
     */
    std::shared_ptr<anch::msg::Connection> connect(std::string_view name) const;

    /*!
     * Create a connection
     *
     * \param configuration the configuration
     *
     * \return the connection
     *
     * \throw anch::msg::MsgException when the driver is not found or when the connection fails
     */
    static std::shared_ptr<anch::msg::Connection> connect(const anch::msg::ConnectionConfiguration& configuration);

    /*!
     * Register a driver
     *
     * \param name the driver name (case is ignored)
     * \param driver the driver
     */
    static void registerDriver(std::string_view name, anch::msg::Driver driver);
    // Methods -

  };

}

/*!
 * Driver libraries entry point (\c libanch-msg-\<driver\>.so ), loaded with \c dlsym
 *
 * \param configuration the connection configuration
 *
 * \return a new connection, deleted by the factory
 */
extern "C" [[gnu::visibility("default")]] anch::msg::Connection* anch_msg_create_connection(const anch::msg::ConnectionConfiguration& configuration);

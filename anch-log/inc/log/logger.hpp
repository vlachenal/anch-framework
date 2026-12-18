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
#pragma once

#include "anch-log-export.hpp"

#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "log/levels.hpp"
#include "log/writer.hpp"

namespace anch::log {

  /*!
   * Logger class.\n
   * Aims to provide logging facilities.\n
   * \n
   * Logging levels are:\n
   * - TRACE
   * - DEBUG
   * - INFO
   * - WARN
   * - ERROR
   * - FATAL
   *
   * \author Vincent Lachenal
   */
  class ANCH_LOG_EXPORT Logger {
    // Inner types +
  private:
    /*!
     * \brief Message concatenation stream
     *
     * Borrows the message stream of the current thread, reused by every message of the thread: its buffer is
     * kept between messages (no allocation once it is large enough) and its formatting state (\c std::hex ,
     * precision, ...) is reset after each message. A message logged while the thread stream is in use (an
     * \c operator<< which logs) gets its own stream.\n
     * The thread stream must not be used by another thread: a message stream lifetime must not span a
     * coroutine suspension (it is used by \c log only, never by \ref LogLine ).
     *
     * \since 0.5
     */
    class ANCH_LOG_EXPORT MessageStream {
      // Attributes +
    private:
      /*! The stream: thread stream or \c _own */
      std::ostringstream* _stream;

      /*! Own stream, when the thread stream is in use */
      std::optional<std::ostringstream> _own;
      // Attributes -

      // Constructors +
    public:
      /*!
       * \ref MessageStream constructor: borrow the thread stream, or create a stream when it is in use
       */
      MessageStream();

      /*!
       * Prohibit \ref MessageStream copy
       */
      MessageStream(const MessageStream&) = delete;
      // Constructors -

      // Destructor +
    public:
      /*!
       * \ref MessageStream destructor: reset the thread stream and give it back
       */
      ~MessageStream() noexcept;
      // Destructor -

      // Methods +
    public:
      /*!
       * Prohibit \ref MessageStream copy
       */
      MessageStream& operator=(const MessageStream&) = delete;

      /*!
       * Get the stream
       *
       * \return the stream to concatenate the message
       */
      std::ostream& stream() noexcept;

      /*!
       * Get the message
       *
       * \return the concatenated message (valid until the next operation on the stream)
       */
      std::string_view view() const noexcept;
      // Methods -
    };
    // Inner types -

    // Attributes +
  private:
    /*! Logger name */
    std::string _name;

    /*! The current logging level */
    anch::log::Level _level;

    /*! Logger writers */
    std::vector<anch::log::Writer*> _writers;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Logger constructor.
     *
     * \param name Logger name
     * \param level The logging level to set
     * \param writers The writers list
     */
    Logger(const std::string& name,
	   const anch::log::Level level,
	   const std::vector<anch::log::Writer*>& writers);
    // Constructors -

    // Destructor +
    /*!
     * \ref Logger destructor
     */
    virtual ~Logger();
    // Destructor -

    // Methods +
  public:
    /*!
     * Concatenate message and log it in TRACE level.\n
     * Removed at compile time when TRACE is lower than \ref anch::log::MIN_LEVEL "MIN_LEVEL" ( \c ANCH_LOG_MIN_LEVEL ).\n
     * Values are always evaluated.
     *
     * \param value The first value of the message to concatenate
     * \param values The other values of the message to concatenate
     */
    template<typename T, typename... Q>
    void trace(const T& value, const Q&... values) const noexcept;

    /*!
     * Concatenate message and log it in DEBUG level.\n
     * Removed at compile time when DEBUG is lower than \ref anch::log::MIN_LEVEL "MIN_LEVEL" ( \c ANCH_LOG_MIN_LEVEL ).\n
     * Values are always evaluated.
     *
     * \param value The first value of the message to concatenate
     * \param values The other values of the message to concatenate
     */
    template<typename T, typename... Q>
    void debug(const T& value, const Q&... values) const noexcept;

    /*!
     * Concatenate message and log it in INFO level.\n
     * Removed at compile time when INFO is lower than \ref anch::log::MIN_LEVEL "MIN_LEVEL" ( \c ANCH_LOG_MIN_LEVEL ).\n
     * Values are always evaluated.
     *
     * \param value The first value of the message to concatenate
     * \param values The other values of the message to concatenate
     */
    template<typename T, typename... Q>
    void info(const T& value, const Q&... values) const noexcept;

    /*!
     * Concatenate message and log it in WARN level.\n
     * Removed at compile time when WARN is lower than \ref anch::log::MIN_LEVEL "MIN_LEVEL" ( \c ANCH_LOG_MIN_LEVEL ).\n
     * Values are always evaluated.
     *
     * \param value The first value of the message to concatenate
     * \param values The other values of the message to concatenate
     */
    template<typename T, typename... Q>
    void warn(const T& value, const Q&... values) const noexcept;

    /*!
     * Concatenate message and log it in ERROR level.\n
     * Removed at compile time when ERROR is lower than \ref anch::log::MIN_LEVEL "MIN_LEVEL" ( \c ANCH_LOG_MIN_LEVEL ).\n
     * Values are always evaluated.
     *
     * \param value The first value of the message to concatenate
     * \param values The other values of the message to concatenate
     */
    template<typename T, typename... Q>
    void error(const T& value, const Q&... values) const noexcept;

    /*!
     * Concatenate message and log it in FATAL level.\n
     * Removed at compile time when FATAL is lower than \ref anch::log::MIN_LEVEL "MIN_LEVEL" ( \c ANCH_LOG_MIN_LEVEL ).\n
     * Values are always evaluated.
     *
     * \param value The first value of the message to concatenate
     * \param values The other values of the message to concatenate
     */
    template<typename T, typename... Q>
    void fatal(const T& value, const Q&... values) const noexcept;

    /*!
     * Check if a message in this level will be written by this logger
     *
     * \param level The message level
     *
     * \return \c true when level is greater or equal to the logger level and the logger has writers
     *
     * \since 0.2
     */
    bool isEnabled(const anch::log::Level& level) const noexcept;

    /*!
     * Write an already formatted message on every writer.\n
     * The level is not checked: check it with \ref isEnabled before formatting the message.\n
     * Writer errors are ignored: a writer error does not prevent other writers to log.
     *
     * \param level The message level
     * \param message The message to write
     *
     * \since 0.2
     */
    void write(const anch::log::Level& level, std::string_view message) const noexcept;

  private:
    /*!
     * Log message when its level is enabled (inlined: a disabled level costs a comparison)
     *
     * \param level The message level
     * \param values The values of the message to concatenate
     */
    template<typename... T>
    void log(const Level& level, const T&... values) const noexcept;

    /*!
     * Concatenate message and write it
     *
     * \param level The message level
     * \param values The values of the message to concatenate
     */
    template<typename... T>
    void concatenate(const Level& level, const T&... values) const noexcept;
    // Methods -

  };

}

#include "log/impl/logger.hpp"

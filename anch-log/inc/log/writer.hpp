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

#include <string>

#include "log/record.hpp"
#include "log/fmt/messageFormatter.hpp"

#include "conf/section.hpp"


namespace anch::log {

  /*!
   * \brief Logger writter definition
   *
   * Writers receive messages with their logger name and level ( \ref Record ) and format them with their
   * \c pattern (\c $m by default).
   *
   * \author Vincent Lachenal
   */
  class ANCH_LOG_EXPORT Writer {

    // Attributes +
  private:
    /*! Message formatter */
    anch::log::fmt::MessageFormatter _formatter;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Writer constructor
     *
     * \param conf the writer's configuration
     */
    Writer(const anch::conf::Section& conf);
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref Writer destructor
     */
    virtual ~Writer();
    // Destructor -

    // Methods +
  public:
    /*!
     * Write message
     *
     * \param record the message with its logger name and level (valid during this call only)
     *
     * \since 0.5
     */
    virtual void write(const anch::log::Record& record) = 0;

  protected:
    /*!
     * Format message according to writer pattern
     *
     * \param record the message
     * \param line the string to append the log line to (it can be reused between messages to keep its memory)
     *
     * \throw std::bad_alloc no memory
     *
     * \since 0.5
     */
    void format(const anch::log::Record& record, std::string& line) const;
    // Methods -

  };

}

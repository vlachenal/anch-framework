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

#include "log/fmt/iFormatter.hpp"

#include <string>

namespace anch::log::fmt {

  /*!
   * MDC value formatter
   *
   * \author Vincent Lachenal
   */
  class ANCH_LOG_EXPORT MDCFormatter: public anch::log::fmt::IFormatter {

  private:
    // Attributes +
    /*! MDC key */
    std::string _key;
    // Attributes -

  public:
    // Constructors +
    /*!
     * \ref MDCFormatter default constructor
     *
     * \param key the MDC key
     */
    MDCFormatter(const std::string& key);
    // Constructors -

    // Destructor +
    /*!
     * \ref MDCFormatter destructor
     */
    virtual ~MDCFormatter();
    // Destructor -

  public:
    /*!
     * Append the value of the key in the map diagnostic context (\c undefined when it is not set)
     *
     * \param record the message
     * \param line the log line to append to
     */
    virtual void format(const anch::log::Record& record, std::string& line) const override;

  };

}

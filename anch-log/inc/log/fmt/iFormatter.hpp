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

namespace anch::log::fmt {

  /*!
   * Provide an interface for every item of a writer pattern: each item appends its part of the log line
   *
   * \author Vincent Lachenal
   */
  class ANCH_LOG_EXPORT IFormatter {
  public:
    /*!
     * \ref IFormatter destructor
     */
    virtual ~IFormatter() {
      // Nothing to do
    }

  public:
    /*!
     * Append the item to the log line
     *
     * \param record the message
     * \param line the log line to append to
     *
     * \throw std::bad_alloc no memory
     *
     * \since 0.5
     */
    virtual void format(const anch::log::Record& record, std::string& line) const = 0;
  };

}

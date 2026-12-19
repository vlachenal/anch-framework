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


namespace anch::log::fmt {

  /*!
   * String formatter
   *
   * \author Vincent Lachenal
   */
  class ANCH_LOG_EXPORT DateFormatter: public anch::log::fmt::IFormatter {
  private:
    // Attributes +
    /*! Date format pattern */
    std::string _dateFormat;
    // Attributes -

  public:
    // Constructors +
    /*!
     * \ref DateFormatter default constructor
     */
    DateFormatter(const std::string& dateFormat);
    // Constructors -

    // Destructor +
    /*!
     * \ref DateFormatter destructor
     */
    ~DateFormatter();
    // Destructor -

  public:
    /*!
     * Append the current date (strftime pattern)
     *
     * \param record the message
     * \param line the log line to append to
     */
    virtual void format(const anch::log::Record& record, std::string& line) const override;

  };

}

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

#include <string_view>

#include "log/levels.hpp"

namespace anch::log {

  /*!
   * \brief Log message given to writers and pattern formatters
   *
   * Texts are views on the logger name and on the message: they are valid during the \ref Writer::write call
   * only (copy them to keep them).
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct Record {
    /*! The logger name */
    std::string_view logger;

    /*! The message level */
    anch::log::Level level;

    /*! The message */
    std::string_view message;
  };

}

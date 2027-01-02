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
//! [example]
#include "conf/configuration.hpp"
#include "log/loggerFactory.hpp"
#include "log/mdc.hpp"

int
main() {
  // Fields of every line: set once, before the first message and the other threads
  anch::log::MDC_CONST["service"] = "orders";
  anch::conf::Configuration::loader().name("logstash").load(); // logstash.ini
  const anch::log::Logger& LOG = anch::log::LoggerFactory::getLogger("org::myapp::Main");

  // Fields of the lines of the current thread
  anch::log::MDC.put("requestId", "42");
  LOG.info("Order of ", 3, " \"items\" received");
  anch::log::MDC.remove("requestId");
  return 0;
}
//! [example]

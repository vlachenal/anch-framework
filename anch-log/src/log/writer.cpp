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
#include "log/writer.hpp"

#include <stdexcept>

#include "log/detail/logstash.hpp"


using anch::log::Writer;
using anch::log::fmt::MessageFormatter;


Writer::Writer(const anch::conf::Section& conf): _formatter(), _logstash(false) {
  const std::string format = conf.getValue<std::string>("format", "pattern");
  if(format == "logstash") {
    _logstash = true;
  } else if(format == "pattern") {
    _formatter.parserPattern(conf.getValue<std::string>("pattern", "$m"));
  } else {
    throw std::invalid_argument("Unknown log format: " + format);
  }
}

Writer::~Writer() {
  // Nothing to do
}

void
Writer::format(const anch::log::Record& record, std::string& line) const {
  if(_logstash) {
    anch::log::detail::appendLogstash(record, line);
  } else {
    _formatter.format(record, line);
  }
}

bool
Writer::structured() const noexcept {
  return _logstash;
}

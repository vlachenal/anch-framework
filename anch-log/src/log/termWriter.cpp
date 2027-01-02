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
#include "log/termWriter.hpp"

#include <iostream>

#include "log/levels.hpp"
#include "cli/formatter.hpp"

using anch::log::ConsoleWriter;


ConsoleWriter::ConsoleWriter(const anch::conf::Section& conf): anch::log::Writer(conf), _mutex(), _line() {
  _color = conf.getValue<bool>("color", false) && !structured();
}

ConsoleWriter::~ConsoleWriter() {
  // Nothing to do
}

void
ConsoleWriter::write(const anch::log::Record& record) {
  std::lock_guard<std::mutex> lock(_mutex);
  _line.clear();
  format(record, _line);
  // No color +
  if(!_color) {
    std::cout << _line << std::endl;
    return;
  }
  // No color -
  // Log with color +
  switch(record.level) {
  case Level::TRACE:
    std::cout << anch::cli::Formatter::format().fgColor({127,127,127}) // Light/mid gray
	      << _line << anch::cli::RESET << std::endl;
    break;
  case Level::INFO:
    std::cout << anch::cli::Formatter::format().fgColor(anch::cli::Color::BLUE)
	      << _line << anch::cli::RESET << std::endl;
    break;
  case Level::WARN:
    std::cout << anch::cli::Formatter::format().fgColor(anch::cli::Color::YELLOW)
	      << _line << anch::cli::RESET << std::endl;
    break;
  case Level::ERROR:
    std::cout << anch::cli::Formatter::format().fgColor(anch::cli::Color::RED)
	      << _line << anch::cli::RESET << std::endl;
    break;
  case Level::FATAL:
    std::cout << anch::cli::Formatter::format().bgColor(anch::cli::Color::RED).blink()
	      << _line << anch::cli::RESET << std::endl;
    break;
  default:
    std::cout << _line << std::endl;
  }
  // Log with color -
}
// Methods -

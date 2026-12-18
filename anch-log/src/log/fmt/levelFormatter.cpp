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
#include "log/fmt/levelFormatter.hpp"

using std::string;

using anch::log::fmt::LevelFormatter;
using anch::log::Level;


LevelFormatter::LevelFormatter() {
  // Nothing to do
}

LevelFormatter::~LevelFormatter() {
  // Nothing to do
}

void
LevelFormatter::format(const anch::log::Record& record, std::string& line) const {
  auto iter = LEVEL_LABEL.find(record.level);
  if(iter != LEVEL_LABEL.end()) {
    line += iter->second;
  }
}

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

namespace anch::sql {

  template<anch::sql::SystemTimePoint T>
  bool
  ResultSet::get(std::size_t idx, T& out) {
    anch::date::DateTime dateTime;
    if(get<anch::date::DateTime>(idx, dateTime)) {
      return true;
    }
    out = std::chrono::floor<typename T::duration>(static_cast<std::chrono::system_clock::time_point>(dateTime));
    return false;
  }

  template<anch::sql::SystemTimePoint T>
  std::optional<T>
  ResultSet::get(std::size_t idx) {
    std::optional<anch::date::DateTime> dateTime = get<anch::date::DateTime>(idx);
    if(!dateTime) {
      return std::nullopt;
    }
    return std::chrono::floor<typename T::duration>(static_cast<std::chrono::system_clock::time_point>(*dateTime));
  }

}
